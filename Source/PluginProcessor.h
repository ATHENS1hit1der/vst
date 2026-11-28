#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <vector>

class ReverseRiserProcessor : public juce::AudioProcessor
{
public:
    ReverseRiserProcessor();
    ~ReverseRiserProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Reverse Riser"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void hardResync (int newWritePos);

    juce::Reverb reverb;
    juce::dsp::StateVariableTPTFilter<float> filter;

    // Two stereo buffers that swap roles each segment: one records, one plays back reversed.
    std::vector<float> bufs[2][2]; // [bufferIndex][channel]
    int recIdx = 0, playIdx = 1;
    int writePos = 0;
    int playLen = 0;      // length of valid reversed material (0 = nothing to play yet)
    int maxSegment = 0;
    double lastLenBeats = 0.0;
    bool wasPlaying = false;

    juce::AudioBuffer<float> wetBuf;
    double sr = 44100.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReverseRiserProcessor)
};
