#include "PluginProcessor.h"
#include <cmath>

namespace
{
    // Segment lengths in beats (4/4 assumed for "bars").
    const double kLengthBeats[] = { 1.0, 2.0, 4.0, 8.0, 16.0, 32.0 };
    const char* kLengthNames[]  = { "1 beat", "2 beats", "1 bar", "2 bars", "4 bars", "8 bars" };
}

ReverseRiserProcessor::ReverseRiserProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout ReverseRiserProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;

    StringArray lengths;
    for (auto* n : kLengthNames) lengths.add (n);

    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "length", 1 }, "Length (sync)", lengths, 2));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "size", 1 },   "Reverb Size",
                                                   NormalisableRange<float> (0.0f, 1.0f), 0.92f));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "damp", 1 },   "Damping",
                                                   NormalisableRange<float> (0.0f, 1.0f), 0.35f));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "curve", 1 },  "Swell Curve",
                                                   NormalisableRange<float> (0.5f, 4.0f), 1.8f));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "sweep", 1 },  "Filter Sweep",
                                                   NormalisableRange<float> (0.0f, 1.0f), 0.6f));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "dry", 1 },    "Dry",
                                                   NormalisableRange<float> (0.0f, 1.0f), 1.0f));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "wet", 1 },    "Wet",
                                                   NormalisableRange<float> (0.0f, 2.0f), 1.0f));
    return l;
}

bool ReverseRiserProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet()  == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void ReverseRiserProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    maxSegment = (int) (sr * 60.0); // cap a segment at 60 s (only matters at very slow tempos)

    for (auto& b : bufs)
        for (auto& c : b)
            c.assign ((size_t) maxSegment, 0.0f);

    recIdx = 0; playIdx = 1; writePos = 0; playLen = 0; wasPlaying = false; lastLenBeats = 0.0;

    wetBuf.setSize (2, juce::jmax (samplesPerBlock, 512));

    reverb.setSampleRate (sr);
    reverb.reset();

    juce::dsp::ProcessSpec spec { sr, (juce::uint32) juce::jmax (samplesPerBlock, 512), 2 };
    filter.prepare (spec);
    filter.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
    filter.setResonance (0.7f);
    filter.reset();
}

void ReverseRiserProcessor::hardResync (int newWritePos)
{
    for (auto& c : bufs[recIdx])  std::fill (c.begin(), c.end(), 0.0f);
    writePos = newWritePos;
    playLen = 0;
    reverb.reset();
    filter.reset();
}

void ReverseRiserProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || maxSegment == 0) return;

    // ---- Host sync -------------------------------------------------------------
    double bpm = 120.0, ppq = 0.0;
    bool playing = false, havePpq = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm())          bpm = *b;
            if (auto p = pos->getPpqPosition()) { ppq = *p; havePpq = true; }
            playing = pos->getIsPlaying();
        }
    bpm = juce::jlimit (20.0, 999.0, bpm);

    const int lengthIdx = juce::jlimit (0, 5, (int) apvts.getRawParameterValue ("length")->load());
    const double lenBeats = kLengthBeats[lengthIdx];
    const double samplesPerBeat = 60.0 / bpm * sr;
    const int segLen = juce::jlimit (1024, maxSegment, (int) std::lround (lenBeats * samplesPerBeat));

    if (lenBeats != lastLenBeats)
    {
        lastLenBeats = lenBeats;
        hardResync (0);
    }

    if (playing && havePpq)
    {
        double phase = std::fmod (ppq, lenBeats);
        if (phase < 0.0) phase += lenBeats;
        const int expected = juce::jlimit (0, segLen - 1, (int) (phase / lenBeats * segLen));

        int diff = std::abs (writePos - expected);
        diff = juce::jmin (diff, segLen - diff);

        if (! wasPlaying || diff > 64)   // transport started or jumped
            hardResync (expected);
    }
    wasPlaying = playing;
    if (writePos >= segLen) writePos = 0;

    // ---- Params ----------------------------------------------------------------
    const float size  = apvts.getRawParameterValue ("size")->load();
    const float damp  = apvts.getRawParameterValue ("damp")->load();
    const float curve = apvts.getRawParameterValue ("curve")->load();
    const float sweep = apvts.getRawParameterValue ("sweep")->load();
    const float dry   = apvts.getRawParameterValue ("dry")->load();
    const float wet   = apvts.getRawParameterValue ("wet")->load();

    juce::Reverb::Parameters rp;
    rp.roomSize = size; rp.damping = damp; rp.wetLevel = 1.0f; rp.dryLevel = 0.0f;
    rp.width = 1.0f;    rp.freezeMode = 0.0f;
    reverb.setParameters (rp);

    // ---- Reverb the input (wet only) -------------------------------------------
    if (wetBuf.getNumSamples() < n) wetBuf.setSize (2, n, false, false, true);
    wetBuf.copyFrom (0, 0, buffer, 0, 0, n);
    wetBuf.copyFrom (1, 0, buffer, 1, 0, n);
    reverb.processStereo (wetBuf.getWritePointer (0), wetBuf.getWritePointer (1), n);

    // ---- Record forward / play back reversed ------------------------------------
    float* ch0 = buffer.getWritePointer (0);
    float* ch1 = buffer.getWritePointer (1);
    const float* w0 = wetBuf.getReadPointer (0);
    const float* w1 = wetBuf.getReadPointer (1);

    const float hi = (float) juce::jmin (18000.0, sr * 0.45);
    const float lo = 200.0f;
    const int fade = 64;

    for (int i = 0; i < n; ++i)
    {
        bufs[recIdx][0][(size_t) writePos] = w0[i];
        bufs[recIdx][1][(size_t) writePos] = w1[i];

        float oL = 0.0f, oR = 0.0f;

        if (playLen > 0 && writePos < playLen)
        {
            const int   rpos = playLen - 1 - writePos;
            const float t = (float) writePos / (float) playLen;
            float g = std::pow (t, curve);

            const int remaining = playLen - writePos;
            if (remaining < fade) g *= (float) remaining / (float) fade;

            if ((i & 31) == 0)
                filter.setCutoffFrequency (hi * std::pow (lo / hi, (1.0f - t) * sweep));

            oL = filter.processSample (0, bufs[playIdx][0][(size_t) rpos]) * g;
            oR = filter.processSample (1, bufs[playIdx][1][(size_t) rpos]) * g;
        }

        ch0[i] = ch0[i] * dry + oL * wet;
        ch1[i] = ch1[i] * dry + oR * wet;

        if (++writePos >= segLen)
        {
            std::swap (recIdx, playIdx);
            playLen = segLen;
            writePos = 0;
        }
    }
}

juce::AudioProcessorEditor* ReverseRiserProcessor::createEditor()
{
    return new juce::GenericAudioProcessorEditor (*this);
}

void ReverseRiserProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void ReverseRiserProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ReverseRiserProcessor();
}
