#include "EditorPanel.h"
#include <vector>
#include <limits>

namespace
{
std::vector<int> nonEmptyLineStarts(const juce::String& text)
{
    std::vector<int> starts;
    int offset = 0;
    while (offset <= text.length())
    {
        const auto foundEnd = text.indexOf(offset, "\n");
        const auto end = foundEnd < 0 ? text.length() : foundEnd;
        if (text.substring(offset, end).trim().isNotEmpty()) starts.push_back(offset);
        if (end == text.length()) break;
        offset = end + 1;
    }
    return starts;
}

int lineForCaret(const std::vector<int>& starts, int caret)
{
    for (std::size_t i = 0; i < starts.size(); ++i)
    {
        const auto next = i + 1 < starts.size() ? starts[i + 1] : std::numeric_limits<int>::max();
        if (caret >= starts[i] && caret < next) return static_cast<int>(i);
    }
    return starts.empty() ? -1 : 0;
}
}

EditorPanel::EditorPanel(VocLyricsAudioProcessor& p) : processor(p)
{
    lyrics.setMultiLine(true, true);
    lyrics.setReturnKeyStartsNewLine(true);
    lyrics.setFont(juce::FontOptions(19.0f));
    lyrics.setScrollbarsShown(true);
    lyrics.setTextToShowWhenEmpty("Paste lyrics here. Put chord names on the line above each lyric.",
                                  juce::Colour(0xff728096));
    lyrics.onTextChange = [this] { processor.setLyricsText(lyrics.getText()); };
    for (auto* button : {&import, &exportFile, &previousSection, &nextSection, &previousLine, &nextLine})
        addAndMakeVisible(*button);
    addAndMakeVisible(lyrics);
    addAndMakeVisible(shareScroll);
    addAndMakeVisible(autoScroll);
    addAndMakeVisible(tapTempoButton);
    addAndMakeVisible(stopTempoButton);
    addAndMakeVisible(useManualBpmButton);
    addAndMakeVisible(tapTempoStatus);
    addAndMakeVisible(manualTempoBpm);
    addAndMakeVisible(autoScrollSpeedLabel);
    addAndMakeVisible(autoScrollSpeed);
    addAndMakeVisible(originalKeyStatus);
    addAndMakeVisible(sourceKeyChoice);
    addAndMakeVisible(transposeStatus);
    addAndMakeVisible(transposeChoice);
    originalKeyStatus.setJustificationType(juce::Justification::centredLeft);
    transposeStatus.setJustificationType(juce::Justification::centredLeft);
    autoScrollSpeedLabel.setText("Speed", juce::dontSendNotification);
    autoScrollSpeedLabel.setJustificationType(juce::Justification::centredLeft);
    autoScrollSpeed.setRange(1.0, 60.0, 1.0);
    autoScrollSpeed.setValue(processor.getAutoScrollLinesPerMinute(), juce::dontSendNotification);
    autoScrollSpeed.setTextValueSuffix(" lines/min");
    autoScrollSpeed.setSliderStyle(juce::Slider::LinearHorizontal);
    autoScrollSpeed.setTextBoxStyle(juce::Slider::TextBoxRight, false, 105, 24);
    autoScrollSpeed.onValueChange = [this]
    {
        processor.setAutoScrollLinesPerMinute(juce::roundToInt(autoScrollSpeed.getValue()));
    };
    autoScroll.onClick = [this]
    {
        const auto enabled = autoScroll.getToggleState();
        if (enabled) shareScroll.setToggleState(false, juce::dontSendNotification);
        processor.setAutoScrollEnabled(enabled);
        autoScroll.setToggleState(processor.isAutoScrollEnabled(), juce::dontSendNotification);
    };
    tapTempoButton.onClick = [this]
    {
        processor.registerTapTempo();
        shareScroll.setToggleState(false, juce::dontSendNotification);
        timerCallback();
    };
    stopTempoButton.onClick = [this] { processor.stopTapTempo(); timerCallback(); };
    manualTempoBpm.setRange(8.0, 300.0, 1.0);
    manualTempoBpm.setValue(processor.getManualTempoBpm(), juce::dontSendNotification);
    manualTempoBpm.setTextValueSuffix(" BPM");
    manualTempoBpm.setSliderStyle(juce::Slider::LinearHorizontal);
    manualTempoBpm.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 76, 24);
    useManualBpmButton.onClick = [this]
    {
        processor.setManualTempoBpm(juce::roundToInt(manualTempoBpm.getValue()));
        shareScroll.setToggleState(false, juce::dontSendNotification);
        timerCallback();
    };
    tapTempoStatus.setJustificationType(juce::Justification::centredLeft);
    sourceKeyChoice.addItem("Source: file", 1);
    for (int pitch = 0; pitch < 12; ++pitch)
        sourceKeyChoice.addItem(juce::String("Source: ") + voclyrics::keyNameForPitchClass(pitch).c_str(), pitch + 2);
    sourceKeyChoice.onChange = [this]
    {
        processor.setSourceKeyForActiveSong(sourceKeyChoice.getSelectedId() - 2);
        refreshKeyControls();
    };
    for (int pitch = 0; pitch < 12; ++pitch)
        transposeChoice.addItem(juce::String("Target: ") + voclyrics::keyNameForPitchClass(pitch).c_str(), pitch + 1);
    transposeChoice.onChange = [this]
    {
        const auto model = processor.getSetlistSnapshot();
        const auto* song = model.activeSong();
        const auto sourcePitch = song != nullptr ? voclyrics::songKeyPitchClass(*song) : -1;
        const auto targetPitch = transposeChoice.getSelectedId() - 1;
        if (sourcePitch >= 0 && targetPitch >= 0)
            processor.setTargetKeyForActiveSong(targetPitch);
        refreshKeyControls();
    };
    previousSection.onClick = [this] { moveSection(-1); };
    nextSection.onClick = [this] { moveSection(1); };
    previousLine.onClick = [this] { moveCaretLine(-1); };
    nextLine.onClick = [this] { moveCaretLine(1); };
    shareScroll.onClick = [this]
    {
        if (shareScroll.getToggleState())
        {
            processor.setAutoScrollEnabled(false);
            processor.stopTapTempo();
            autoScroll.setToggleState(false, juce::dontSendNotification);
            timerCallback();
        }
        else processor.setSharedScrollLine(-1);
    };
    import.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser>("Import lyrics", juce::File(), "*.txt;*.lrc");
        const juce::Component::SafePointer<EditorPanel> safe(this);
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safe](const juce::FileChooser& fileChooser)
            {
                if (safe == nullptr) return;
                const auto file = fileChooser.getResult();
                if (file.existsAsFile()) { safe->lyrics.setText(file.loadFileAsString(), false); safe->processor.setLyricsText(safe->lyrics.getText()); }
            });
    };
    exportFile.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser>("Export lyrics", juce::File("Lyrics.txt"), "*.txt");
        const juce::Component::SafePointer<EditorPanel> safe(this);
        chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
            [safe](const juce::FileChooser& fileChooser)
            {
                if (safe == nullptr) return;
                const auto file = fileChooser.getResult();
                if (file != juce::File()) file.replaceWithText(safe->processor.getLyricsText());
            });
    };
    loadFromProcessor();
    startTimerHz(12);
}
void EditorPanel::resized()
{
    auto area = getLocalBounds().reduced(12);
    auto controls = area.removeFromTop(42);
    import.setBounds(controls.removeFromLeft(130).reduced(3));
    exportFile.setBounds(controls.removeFromLeft(130).reduced(3));
    previousSection.setBounds(controls.removeFromLeft(120).reduced(3));
    nextSection.setBounds(controls.removeFromLeft(120).reduced(3));
    auto sharedControls = area.removeFromTop(38);
    shareScroll.setBounds(sharedControls.removeFromLeft(130).reduced(3));
    previousLine.setBounds(sharedControls.removeFromLeft(125).reduced(3));
    nextLine.setBounds(sharedControls.removeFromLeft(125).reduced(3));
    auto keyControls = area.removeFromTop(38);
    originalKeyStatus.setBounds(keyControls.removeFromLeft(96).reduced(3));
    sourceKeyChoice.setBounds(keyControls.removeFromLeft(125).reduced(3));
    transposeStatus.setBounds(keyControls.removeFromLeft(170).reduced(3));
    transposeChoice.setBounds(keyControls.removeFromLeft(110).reduced(3));
    auto autoControls = area.removeFromTop(40);
    autoScroll.setBounds(autoControls.removeFromLeft(130).reduced(3));
    autoScrollSpeedLabel.setBounds(autoControls.removeFromLeft(55).reduced(3));
    autoScrollSpeed.setBounds(autoControls.removeFromLeft(235).reduced(3));
    auto tempoControls = area.removeFromTop(40);
    manualTempoBpm.setBounds(tempoControls.removeFromLeft(178).reduced(3));
    useManualBpmButton.setBounds(tempoControls.removeFromLeft(90).reduced(3));
    tapTempoButton.setBounds(tempoControls.removeFromLeft(110).reduced(3));
    stopTempoButton.setBounds(tempoControls.removeFromLeft(54).reduced(3));
    tapTempoStatus.setBounds(tempoControls.reduced(3));
    area.removeFromTop(4);
    lyrics.setBounds(area);
}

void EditorPanel::moveCaretLine(int direction)
{
    const auto text = lyrics.getText();
    const auto starts = nonEmptyLineStarts(text);
    if (starts.empty()) return;
    const auto current = lineForCaret(starts, lyrics.getCaretPosition());
    const auto target = juce::jlimit(0, static_cast<int>(starts.size()) - 1, current + direction);
    lyrics.setCaretPosition(starts[static_cast<std::size_t>(target)]);
    shareScroll.setToggleState(true, juce::sendNotification);
    processor.setSharedScrollLine(target);
}

void EditorPanel::timerCallback()
{
    refreshKeyControls();
    const auto followsHost = processor.getTransportSnapshot().hasPosition;
    autoScroll.setToggleState(processor.isAutoScrollEnabled(), juce::dontSendNotification);
    autoScrollSpeed.setValue(processor.getAutoScrollLinesPerMinute(), juce::dontSendNotification);
    autoScroll.setEnabled(! followsHost);
    autoScrollSpeed.setEnabled(! followsHost);
    const auto tapActive = processor.isTapTempoEnabled();
    const auto bpm = processor.getTapTempoBpm();
    tapTempoStatus.setText(followsHost ? juce::String("Following DAW tempo and beat")
                                  : (bpm > 0 ? juce::String(bpm) + " BPM / bar"
                                  : (tapActive ? juce::String("Tap ") + juce::String(juce::jmin(4, processor.getTapTempoTapCount())) + "/4"
                                               : juce::String("Shift+Space"))),
                           juce::dontSendNotification);
    tapTempoButton.setEnabled(! followsHost && processor.hostControlsSharedScroll());
    useManualBpmButton.setEnabled(! followsHost && processor.hostControlsSharedScroll());
    manualTempoBpm.setEnabled(! followsHost);
    stopTempoButton.setEnabled(! followsHost && tapActive);
    if (tapActive) shareScroll.setToggleState(false, juce::dontSendNotification);
    if (! shareScroll.getToggleState()) return;
    const auto text = lyrics.getText();
    processor.setSharedScrollLine(lineForCaret(nonEmptyLineStarts(text), lyrics.getCaretPosition()));
}

void EditorPanel::moveSection(int direction)
{
    const auto text = lyrics.getText();
    const auto caret = lyrics.getCaretPosition();
    std::vector<int> starts;
    int offset = 0;
    while (offset < text.length())
    {
        const auto end = text.indexOf(offset, "\n");
        const auto lineEnd = end < 0 ? text.length() : end;
        const auto line = text.substring(offset, lineEnd).trim();
        if (line.startsWithChar('[') && line.endsWithChar(']') && ! line.containsChar(':'))
            starts.push_back(offset);
        offset = lineEnd + 1;
    }
    if (starts.empty()) return;
    if (direction > 0)
    {
        for (const auto start : starts) if (start > caret) { lyrics.setCaretPosition(start); return; }
        lyrics.setCaretPosition(starts.front());
    }
    else
    {
        for (auto it = starts.rbegin(); it != starts.rend(); ++it) if (*it < caret) { lyrics.setCaretPosition(*it); return; }
        lyrics.setCaretPosition(starts.back());
    }
}
void EditorPanel::loadFromProcessor()
{
    const auto text = processor.getLyricsText();
    if (lyrics.getText() != text) lyrics.setText(text, false);
    manualTempoBpm.setValue(processor.getManualTempoBpm(), juce::dontSendNotification);
    refreshKeyControls();
}

void EditorPanel::focusLyricsMatch(const juce::String& query)
{
    if (query.isEmpty()) return;
    const auto position = lyrics.getText().indexOfIgnoreCase(query);
    if (position < 0) return;
    lyrics.grabKeyboardFocus();
    lyrics.setCaretPosition(position);
    lyrics.setHighlightedRegion(juce::Range<int>(position, position + query.length()));
}

void EditorPanel::refreshKeyControls()
{
    const auto model = processor.getSetlistSnapshot();
    const auto* song = model.activeSong();
    const auto sourcePitch = song != nullptr ? voclyrics::songKeyPitchClass(*song) : -1;
    sourceKeyChoice.setSelectedId(song != nullptr ? song->sourceKeyOverride + 2 : 1, juce::dontSendNotification);
    const auto semitones = processor.getTransposeSemitones();
    transposeStatus.setText(juce::String("TRANSPOSED BY: ") + juce::String(semitones), juce::dontSendNotification);
    if (sourcePitch < 0)
    {
        originalKeyStatus.setText("Add Key- A#", juce::dontSendNotification);
        transposeChoice.setEnabled(false);
        transposeChoice.setSelectedId(0, juce::dontSendNotification);
        return;
    }
    originalKeyStatus.setText(juce::String("Key- ") + voclyrics::keyNameForPitchClass(sourcePitch).c_str(),
                              juce::dontSendNotification);
    transposeChoice.setEnabled(true);
    const auto targetPitch = (sourcePitch + semitones + 120) % 12;
    transposeChoice.setSelectedId(targetPitch + 1, juce::dontSendNotification);
}
