#include "DisplayView.h"
#include "Lyrics/ChordTransposer.h"
#include "Lyrics/LrcParser.h"
#include <cmath>
#include <cctype>
#include <utility>
#include <vector>

namespace
{
bool isDividerLine(const std::string& text)
{
    auto visible = std::size_t { 0 };
    for (const auto character : text)
    {
        if (std::isspace(static_cast<unsigned char>(character))) continue;
        if (character != '-' && character != '_' && character != '=') return false;
        ++visible;
    }
    return visible >= 3;
}

struct DisplayBlock
{
    int sourceIndex = 0;
    juce::String chords;
    juce::String lyrics;
    juce::String section;
};

}

DisplayView::DisplayView(VocLyricsAudioProcessor& p) : processor(p)
{
    setWantsKeyboardFocus(true);
    addAndMakeVisible(proportional);
    addAndMakeVisible(clock);
    addAndMakeVisible(autoScroll);
    addAndMakeVisible(tapTempoButton);
    addAndMakeVisible(stopTempoButton);
    addAndMakeVisible(useManualBpmButton);
    addAndMakeVisible(tapTempoStatus);
    addAndMakeVisible(manualTempoBpm);
    addAndMakeVisible(autoScrollSpeed);
    addAndMakeVisible(sourceKeyChoice);
    addAndMakeVisible(targetKeyChoice);
    addAndMakeVisible(songSearch);
    addAndMakeVisible(songResults);
    addAndMakeVisible(zoomOutButton);
    addAndMakeVisible(zoomInButton);
    addAndMakeVisible(zoomStatus);
    addAndMakeVisible(upButton);
    addAndMakeVisible(downButton);
    upButton.onClick = [this] { processor.moveSharedScrollLine(-2); };
    downButton.onClick = [this] { processor.moveSharedScrollLine(2); };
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
        processor.setAutoScrollEnabled(autoScroll.getToggleState());
        autoScroll.setToggleState(processor.isAutoScrollEnabled(), juce::dontSendNotification);
    };
    tapTempoButton.onClick = [this] { processor.registerTapTempo(); };
    stopTempoButton.onClick = [this] { processor.stopTapTempo(); };
    manualTempoBpm.setRange(8.0, 300.0, 1.0);
    manualTempoBpm.setValue(processor.getManualTempoBpm(), juce::dontSendNotification);
    manualTempoBpm.setTextValueSuffix(" BPM");
    manualTempoBpm.setSliderStyle(juce::Slider::LinearHorizontal);
    manualTempoBpm.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 76, 24);
    useManualBpmButton.onClick = [this]
    {
        processor.setManualTempoBpm(juce::roundToInt(manualTempoBpm.getValue()));
    };
    tapTempoStatus.setJustificationType(juce::Justification::centredLeft);
    sourceKeyChoice.addItem("Source: file", 1);
    for (int pitch = 0; pitch < 12; ++pitch)
        sourceKeyChoice.addItem(juce::String("Source: ") + voclyrics::keyNameForPitchClass(pitch).c_str(), pitch + 2);
    sourceKeyChoice.onChange = [this]
    {
        processor.setSourceKeyForActiveSong(sourceKeyChoice.getSelectedId() - 2);
    };
    targetKeyChoice.setTextWhenNothingSelected("Target key");
    for (int pitch = 0; pitch < 12; ++pitch)
        targetKeyChoice.addItem(juce::String("Target: ") + voclyrics::keyNameForPitchClass(pitch).c_str(), pitch + 1);
    targetKeyChoice.onChange = [this]
    {
        const auto model = processor.getSetlistSnapshot();
        const auto* song = model.activeSong();
        const auto sourcePitch = song != nullptr ? voclyrics::songKeyPitchClass(*song) : -1;
        const auto targetPitch = targetKeyChoice.getSelectedId() - 1;
        if (sourcePitch >= 0 && targetPitch >= 0)
            processor.setTargetKeyForActiveSong(targetPitch);
    };
    songSearch.setTextToShowWhenEmpty("Search songs (Ctrl+F)", juce::Colour(0xff728096));
    songSearch.onTextChange = [this] { refreshSongMatches(); };
    songSearch.onReturnKey = [this]
    {
        if (! matchingSongIndices.empty())
        {
            processor.selectSong(matchingSongIndices.front());
            grabKeyboardFocus();
        }
    };
    songResults.setTextWhenNothingSelected("Song matches");
    songResults.onChange = [this]
    {
        const auto index = songResults.getSelectedId() - 1;
        if (index >= 0)
        {
            processor.selectSong(index);
            grabKeyboardFocus();
        }
    };
    zoomStatus.setJustificationType(juce::Justification::centred);
    zoomOutButton.setTooltip("Smaller text, more lines on this screen");
    zoomInButton.setTooltip("Larger text, fewer lines on this screen");
    zoomOutButton.onClick = [this]
    {
        processor.setHostZoomPercent(processor.getHostZoomPercent() - 10);
        timerCallback();
    };
    zoomInButton.onClick = [this]
    {
        processor.setHostZoomPercent(processor.getHostZoomPercent() + 10);
        timerCallback();
    };
    for (auto* button : { &upButton, &downButton })
    {
        button->setColour(juce::TextButton::buttonColourId, juce::Colour(0xff102017));
        button->setColour(juce::TextButton::textColourOffId, juce::Colour(0xff59efad));
    }
    startTimerHz(20);
}
void DisplayView::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff060907));
    juce::ColourGradient glow(juce::Colour(0x4439d99b), getWidth() * 0.5f, 0.0f,
                              juce::Colour(0x000b120e), getWidth() * 0.5f, getHeight() * 0.65f, false);
    g.setGradientFill(glow);
    g.fillRect(getLocalBounds());

    g.setColour(juce::Colour(0xff9bb7a7));
    g.setFont(juce::FontOptions(15.0f, juce::Font::bold));
    g.drawText(roleText + "  |  " + keyText + "  |  " + transposeText,
               40, 76, juce::jmax(100, getWidth() - 310), 22, juce::Justification::centredLeft);
    auto syncBadge = juce::Rectangle<float>(static_cast<float>(getWidth() - 258), 73.0f, 218.0f, 28.0f);
    g.setColour(juce::Colour(0xff123a29));
    g.fillRoundedRectangle(syncBadge, 10.0f);
    g.setColour(juce::Colour(0xff9df4c1));
    g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
    g.drawFittedText(transportText, syncBadge.reduced(6.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1);
    g.setColour(juce::Colour(0xfff5f7fa));
    g.setFont(juce::FontOptions(22.0f, juce::Font::bold));
    g.drawText(titleText, 40, 100, getWidth() - 80, 30, juce::Justification::centred);

    auto sheet = getLocalBounds().reduced(20);
    sheet.removeFromTop(112);
    sheet.removeFromBottom(18);
    g.setColour(juce::Colour(0xff0d1711));
    g.fillRoundedRectangle(sheet.toFloat(), 22.0f);
    g.setColour(juce::Colour(0xff2a513d));
    g.drawRoundedRectangle(sheet.toFloat(), 22.0f, 1.0f);

    auto sheetHeader = sheet.reduced(30, 18).removeFromTop(28);
    auto sectionBadge = sheetHeader.removeFromLeft(juce::jmin(220, sheetHeader.getWidth() / 2));
    g.setColour(juce::Colour(0xff163223));
    g.fillRoundedRectangle(sectionBadge.toFloat(), 6.0f);
    g.setColour(juce::Colour(0xffdff7e8));
    g.setFont(juce::FontOptions(13.0f, juce::Font::bold));
    g.drawFittedText(sectionText.isNotEmpty() ? sectionText : "SONG", sectionBadge.reduced(9, 2),
                     juce::Justification::centredLeft, 1);

    auto currentArea = sheet.reduced(20, 32);
    currentArea.removeFromTop(20);
    currentArea.removeFromRight(48);
    const auto rowHeight = juce::jmax(1, currentArea.getHeight() / visibleRowCount);
    const auto lyricSize = proportional.getToggleState()
        ? juce::jlimit(8.0f, 32.0f, static_cast<float>(rowHeight) * 0.50f)
        : juce::jlimit(8.0f, 30.0f, static_cast<float>(rowHeight) * 0.48f);
    const auto drawRows = [&](const std::array<juce::String, 25>& chords,
                              const std::array<juce::String, 25>& lyricLines, float offset)
    {
        auto area = currentArea.translated(0, juce::roundToInt(offset));
        const juce::Graphics::ScopedSaveState save(g);
        g.reduceClipRegion(currentArea);
        for (int i = 0; i < visibleRowCount; ++i)
        {
            auto row = area.removeFromTop(rowHeight);
            auto chordArea = row.removeFromTop(juce::jmax(1, row.getHeight() / 2));
            if (i == 0)
            {
                g.setColour(juce::Colour(0xff123a29));
                g.fillRoundedRectangle(juce::Rectangle<float>(static_cast<float>(sheet.getX() + 12),
                                                              static_cast<float>(chordArea.getY() - 4),
                                                              static_cast<float>(sheet.getWidth() - 24),
                                                              static_cast<float>(rowHeight - 2)), 9.0f);
            }
            g.setColour(juce::Colour(0xff8ff3bc));
            g.setFont(juce::FontOptions(juce::jlimit(8.0f, 30.0f, lyricSize * 0.96f), juce::Font::bold));
            g.drawFittedText(chords[static_cast<std::size_t>(i)], chordArea, juce::Justification::centredLeft, 1);
            g.setColour(juce::Colour(0xffeffff4));
            g.setFont(juce::FontOptions(lyricSize, i == 0 ? juce::Font::bold : juce::Font::plain));
            g.drawFittedText(lyricLines[static_cast<std::size_t>(i)], row, juce::Justification::centredLeft, 1);
        }
    };
    if (animationStartMilliseconds > 0.0)
    {
        const auto elapsed = juce::Time::getMillisecondCounterHiRes() - animationStartMilliseconds;
        const auto linear = juce::jlimit(0.0f, 1.0f, static_cast<float>(elapsed / 420.0));
        const auto eased = 1.0f - std::pow(1.0f - linear, 3.0f);
        const auto distance = static_cast<float>(rowHeight * animationRows * animationDirection);
        drawRows(previousChords, previousLyrics, -distance * eased);
        drawRows(visibleChords, visibleLyrics, distance * (1.0f - eased));
    }
    else drawRows(visibleChords, visibleLyrics, 0.0f);
    if (clock.getToggleState())
    {
        g.setColour(juce::Colour(0xff9bb7a7));
        g.setFont(juce::FontOptions(18.0f));
        g.drawText(clockText, getWidth() - 120, 20, 95, 28, juce::Justification::centredRight);
    }
}
void DisplayView::resized()
{
    auto top = getLocalBounds().removeFromTop(38).reduced(8, 4);
    proportional.setBounds(top.removeFromLeft(125));
    clock.setBounds(top.removeFromLeft(75));
    autoScroll.setBounds(top.removeFromLeft(105));
    autoScrollSpeed.setBounds(top.removeFromLeft(200));
    tapTempoButton.setBounds(top.removeFromLeft(95));
    stopTempoButton.setBounds(top.removeFromLeft(50));
    tapTempoStatus.setBounds(top.removeFromLeft(100));
    auto tempoAndKey = getLocalBounds();
    tempoAndKey.removeFromTop(40);
    tempoAndKey = tempoAndKey.removeFromTop(34).reduced(8, 4);
    manualTempoBpm.setBounds(tempoAndKey.removeFromLeft(175));
    useManualBpmButton.setBounds(tempoAndKey.removeFromLeft(92));
    sourceKeyChoice.setBounds(tempoAndKey.removeFromLeft(115));
    targetKeyChoice.setBounds(tempoAndKey.removeFromLeft(120));
    tempoAndKey.removeFromLeft(6);
    songSearch.setBounds(tempoAndKey.removeFromLeft(190));
    tempoAndKey.removeFromLeft(6);
    songResults.setBounds(tempoAndKey.removeFromLeft(190));
    tempoAndKey.removeFromLeft(6);
    zoomOutButton.setBounds(tempoAndKey.removeFromLeft(32));
    zoomStatus.setBounds(tempoAndKey.removeFromLeft(50));
    zoomInButton.setBounds(tempoAndKey.removeFromLeft(32));
    auto controls = getLocalBounds().removeFromRight(82).withSizeKeepingCentre(62, 154);
    upButton.setBounds(controls.removeFromTop(70));
    controls.removeFromTop(14);
    downButton.setBounds(controls.removeFromTop(70));
}
void DisplayView::visibilityChanged()
{
    if (isVisible()) refreshSongMatches();
}
void DisplayView::focusSongSearch()
{
    songSearch.grabKeyboardFocus();
    songSearch.selectAll();
}
void DisplayView::refreshSongMatches()
{
    const auto model = processor.getSetlistSnapshot();
    const auto query = songSearch.getText().trim();
    matchingSongIndices.clear();
    songResults.clear(juce::dontSendNotification);
    for (int i = 0; i < static_cast<int>(model.songs().size()); ++i)
    {
        const auto title = juce::String(model.songs()[static_cast<std::size_t>(i)].title.c_str());
        if (query.isNotEmpty() && ! title.containsIgnoreCase(query)) continue;
        matchingSongIndices.push_back(i);
        songResults.addItem(title, i + 1);
    }
    songResults.setTextWhenNothingSelected(matchingSongIndices.empty() ? "No songs found" : "Song matches");
}
void DisplayView::timerCallback()
{
    const auto zoomPercent = processor.getHostZoomPercent();
    const auto desiredRows = juce::jlimit(8, 25, juce::roundToInt(1500.0 / static_cast<double>(zoomPercent)));
    if (desiredRows != visibleRowCount)
    {
        visibleRowCount = desiredRows;
        displaySourceIndex = -1;
        animationStartMilliseconds = 0.0;
    }
    zoomStatus.setText(juce::String(zoomPercent) + "%", juce::dontSendNotification);
    const auto model = processor.getSetlistSnapshot();
    const auto* song = model.activeSong();
    const auto songId = song != nullptr ? juce::String(song->id.c_str()) : juce::String();
    if (songId != displayedSongId)
    {
        displayedSongId = songId;
        displaySourceIndex = -1;
        animationStartMilliseconds = 0.0;
        manualTempoBpm.setValue(processor.getManualTempoBpm(), juce::dontSendNotification);
    }
    titleText = song != nullptr ? song->title : "LiveLyrics";
    transposeText = juce::String("TRANSPOSED BY: ") + juce::String(processor.getTransposeSemitones());
    const auto sourcePitch = song != nullptr ? voclyrics::songKeyPitchClass(*song) : -1;
    sourceKeyChoice.setSelectedId(song != nullptr ? song->sourceKeyOverride + 2 : 1, juce::dontSendNotification);
    const auto targetPitch = sourcePitch >= 0 ? (sourcePitch + processor.getTransposeSemitones() + 120) % 12 : -1;
    targetKeyChoice.setEnabled(sourcePitch >= 0);
    targetKeyChoice.setSelectedId(targetPitch >= 0 ? targetPitch + 1 : 0, juce::dontSendNotification);
    keyText = sourcePitch >= 0
        ? juce::String("Key- ") + voclyrics::keyNameForPitchClass(sourcePitch).c_str() + " → "
            + voclyrics::keyNameForPitchClass(targetPitch).c_str()
        : juce::String("Add Key- A#");
    roleText = processor.getHostRole().toUpperCase();
    const auto transport = processor.getTransportSnapshot();
    if (transport.hasBeatPosition && transport.tempoBpm > 0.0)
        transportText = juce::String("DAW SYNC  ·  ") + juce::String(juce::roundToInt(transport.tempoBpm))
            + " BPM  ·  " + juce::String(transport.timeSignatureNumerator) + "/"
            + juce::String(transport.timeSignatureDenominator);
    else if (transport.hasPosition)
        transportText = "HOST TIMECODE SYNC";
    else
        transportText = "LOCAL SCROLL";
    sectionText = "SONG";
    std::array<juce::String, 25> nextChords, nextLyrics;
    auto nextSourceIndex = -1;
    if (song != nullptr && ! song->lyrics.empty())
    {
        auto position = transport.positionSeconds;
        if (song->startSeconds >= 0.0) position -= song->startSeconds;
        auto active = processor.getSharedScrollLine();
        if (active < 0) active = voclyrics::activeLineAt(*song, position);
        if (active < 0) active = 0;
        active = juce::jlimit(0, static_cast<int>(song->lyrics.size()) - 1, active);
        std::vector<DisplayBlock> blocks;
        juce::String currentSection { "SONG" };
        for (int i = 0; i < static_cast<int>(song->lyrics.size()); ++i)
        {
            const auto& line = song->lyrics[static_cast<std::size_t>(i)];
            if (line.isSection)
            {
                currentSection = juce::String(line.text).toUpperCase();
                continue;
            }
            if (isDividerLine(line.text) || voclyrics::isSongKeyLine(line.text)) continue;
            DisplayBlock block;
            block.sourceIndex = i;
            block.section = currentSection;
            if (voclyrics::isChordOnlyLine(line.text) && i + 1 < static_cast<int>(song->lyrics.size())
                && ! song->lyrics[static_cast<std::size_t>(i + 1)].isSection)
            {
                block.chords = juce::String(line.text);
                block.lyrics = juce::String(song->lyrics[static_cast<std::size_t>(++i)].text);
            }
            else
            {
                block.lyrics = juce::String(line.text);
            }
            blocks.push_back(std::move(block));
        }
        std::size_t start = 0;
        for (std::size_t i = 0; i < blocks.size(); ++i)
            if (blocks[i].sourceIndex <= active) start = i;
        if (! blocks.empty())
        {
            sectionText = blocks[start].section;
            nextSourceIndex = static_cast<int>(start);
        }
        for (std::size_t i = 0; i < static_cast<std::size_t>(visibleRowCount) && start + i < blocks.size(); ++i)
        {
            nextChords[i] = juce::String(voclyrics::transposeChordLine(
                blocks[start + i].chords.toStdString(), processor.getTransposeSemitones()));
            nextLyrics[i] = blocks[start + i].lyrics;
        }
    }
    if (nextSourceIndex != displaySourceIndex)
    {
        if (displaySourceIndex >= 0 && nextSourceIndex >= 0)
        {
            previousChords = visibleChords;
            previousLyrics = visibleLyrics;
            animationDirection = nextSourceIndex > displaySourceIndex ? 1 : -1;
            animationRows = juce::jlimit(1, visibleRowCount, std::abs(nextSourceIndex - displaySourceIndex));
            animationStartMilliseconds = juce::Time::getMillisecondCounterHiRes();
        }
        displaySourceIndex = nextSourceIndex;
    }
    visibleChords = std::move(nextChords);
    visibleLyrics = std::move(nextLyrics);
    if (animationStartMilliseconds > 0.0
        && juce::Time::getMillisecondCounterHiRes() - animationStartMilliseconds >= 420.0)
        animationStartMilliseconds = 0.0;
    clockText = juce::Time::getCurrentTime().formatted("%H:%M");
    const auto hostControls = processor.hostControlsSharedScroll();
    const auto followsHost = transport.hasPosition;
    autoScroll.setToggleState(processor.isAutoScrollEnabled(), juce::dontSendNotification);
    autoScroll.setEnabled(hostControls && ! followsHost);
    autoScrollSpeed.setValue(processor.getAutoScrollLinesPerMinute(), juce::dontSendNotification);
    autoScrollSpeed.setEnabled(hostControls && ! followsHost);
    const auto tapActive = processor.isTapTempoEnabled();
    const auto bpm = processor.getTapTempoBpm();
    tapTempoStatus.setText(followsHost ? juce::String("Following DAW beat")
                                  : (bpm > 0 ? juce::String(bpm) + " BPM / bar"
                                  : (tapActive ? juce::String("Tap ") + juce::String(juce::jmin(4, processor.getTapTempoTapCount())) + "/4"
                                               : juce::String("Shift+Space"))),
                           juce::dontSendNotification);
    tapTempoButton.setEnabled(hostControls && ! followsHost);
    useManualBpmButton.setEnabled(hostControls && ! followsHost);
    manualTempoBpm.setEnabled(! followsHost);
    stopTempoButton.setEnabled(! followsHost && tapActive);
    upButton.setEnabled(hostControls && ! followsHost);
    downButton.setEnabled(hostControls && ! followsHost);
    repaint();
}

