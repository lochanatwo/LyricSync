#include "PluginEditor.h"

VocLyricsAudioProcessorEditor::VocLyricsAudioProcessorEditor(VocLyricsAudioProcessor& processor)
    : AudioProcessorEditor(&processor), audioProcessor(processor), setlist(processor),
      editor(processor), remote(processor), display(processor)
{
    setLookAndFeel(&lookAndFeel);
    setSize(1380, 840);
    addAndMakeVisible(setlist);
    addAndMakeVisible(editor);
    addAndMakeVisible(remote);
    addAndMakeVisible(display);
    addAndMakeVisible(displayToggle);
    setWantsKeyboardFocus(true);
    setlist.setShortcutHandler([this](const juce::KeyPress& key) { return keyPressed(key); });
    editor.setShortcutHandler([this](const juce::KeyPress& key) { return keyPressed(key); });
    display.setShortcutHandler([this](const juce::KeyPress& key)
    {
        if (key.getModifiers().isCommandDown()
            && (key.getKeyCode() == 'F' || key.getKeyCode() == 'f')) return keyPressed(key);
        if (key.getModifiers().isShiftDown() && key.getKeyCode() == juce::KeyPress::spaceKey)
            return keyPressed(key);
        return false;
    });
    display.setVisible(false);
    displayToggle.onClick = [this]
    {
        manualDisplayMode = ! manualDisplayMode;
        displayToggle.setButtonText(manualDisplayMode ? "Edit lyrics" : "Performance view");
        timerCallback();
    };
    setlist.onSelectionChanged = [this] { reloadSong(); };
    startTimerHz(20);
}

VocLyricsAudioProcessorEditor::~VocLyricsAudioProcessorEditor()
{
    setLookAndFeel(nullptr);
}

void VocLyricsAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff0a1018));
    juce::ColourGradient glow(juce::Colour(0x252ed4a7), getWidth() * 0.52f, 58.0f,
                              juce::Colour(0x000a1018), getWidth() * 0.52f, getHeight() * 0.75f, false);
    g.setGradientFill(glow);
    g.fillRect(getLocalBounds().withTrimmedTop(58));
    g.setColour(juce::Colour(0xff101a27));
    g.fillRect(0, 0, getWidth(), 58);
    g.setColour(juce::Colour(0xff26374b));
    g.drawHorizontalLine(57, 0.0f, static_cast<float>(getWidth()));

    const auto mark = juce::Rectangle<float>(18.0f, 13.0f, 32.0f, 32.0f);
    g.setColour(juce::Colour(0xff173d38));
    g.fillRoundedRectangle(mark, 10.0f);
    g.setColour(juce::Colour(0xff72edc4));
    g.drawLine(mark.getX() + 8.0f, mark.getY() + 11.0f, mark.getX() + 23.0f, mark.getY() + 11.0f, 2.0f);
    g.drawLine(mark.getX() + 8.0f, mark.getY() + 17.0f, mark.getX() + 21.0f, mark.getY() + 17.0f, 2.0f);
    g.drawLine(mark.getX() + 8.0f, mark.getY() + 23.0f, mark.getX() + 17.0f, mark.getY() + 23.0f, 2.0f);
    g.setColour(juce::Colour(0xfff06c50));
    g.fillEllipse(mark.getX() + 22.0f, mark.getY() + 9.0f, 4.0f, 4.0f);
    g.setColour(juce::Colour(0xfff2f6fb));
    g.setFont(juce::FontOptions(19.0f, juce::Font::bold));
    g.drawText("LiveLyrics", 60, 8, 180, 28, juce::Justification::centredLeft);
    g.setColour(juce::Colour(0xff7e91a7));
    g.setFont(juce::FontOptions(9.0f, juce::Font::bold));
    g.drawText("LIVE PERFORMANCE WORKSPACE", 61, 34, 250, 15, juce::Justification::centredLeft);

    const auto transport = audioProcessor.getTransportSnapshot();
    if (transport.hasPosition || transport.hasBeatPosition)
    {
        const auto status = transport.hasBeatPosition && transport.tempoBpm > 0.0
            ? juce::String("DAW SYNC  ·  ") + juce::String(juce::roundToInt(transport.tempoBpm)) + " BPM"
            : juce::String("HOST TRANSPORT");
        auto badge = juce::Rectangle<float>(getWidth() - 324.0f, 15.0f, 142.0f, 28.0f);
        g.setColour(juce::Colour(0xff15342f));
        g.fillRoundedRectangle(badge, 10.0f);
        g.setColour(juce::Colour(0xff73e8c0));
        g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
        g.drawFittedText(status, badge.toNearestInt(), juce::Justification::centred, 1);
    }

    g.setColour(juce::Colour(0xff26374b));
    g.drawVerticalLine(setlist.getRight(), 58.0f, static_cast<float>(getHeight()));
    g.drawVerticalLine(remote.getX(), 58.0f, static_cast<float>(getHeight()));
}

void VocLyricsAudioProcessorEditor::resized()
{
    auto bounds = getLocalBounds().withTrimmedTop(58).reduced(10, 8);
    const auto sideWidth = juce::jlimit(220, 270, getWidth() / 5);
    setlist.setBounds(bounds.removeFromLeft(sideWidth).reduced(4, 0));
    remote.setBounds(bounds.removeFromRight(280).reduced(4, 0));
    editor.setBounds(bounds.reduced(8, 0));
    display.setBounds(getLocalBounds());
    displayToggle.setBounds(getWidth() - 168, 14, 150, 30);
    displayToggle.toFront(false);
}

bool VocLyricsAudioProcessorEditor::keyPressed(const juce::KeyPress& key)
{
    if (key.getModifiers().isShiftDown() && key.getKeyCode() == juce::KeyPress::spaceKey)
    {
        if (! tapShortcutHeld) audioProcessor.registerTapTempo();
        tapShortcutHeld = true;
        return true;
    }
    if (key.getModifiers().isCommandDown()
        && (key.getKeyCode() == 'F' || key.getKeyCode() == 'f'))
    {
        if (displayMode)
        {
            display.focusSongSearch();
            return true;
        }
        manualDisplayMode = false;
        timerCallback();
        setlist.focusSearch();
        return true;
    }
    if (displayMode && ! audioProcessor.getTransportSnapshot().hasPosition
        && key.getKeyCode() == juce::KeyPress::upKey)
    {
        audioProcessor.moveSharedScrollLine(-2);
        return true;
    }
    if (displayMode && ! audioProcessor.getTransportSnapshot().hasPosition
        && key.getKeyCode() == juce::KeyPress::downKey)
    {
        audioProcessor.moveSharedScrollLine(2);
        return true;
    }
    return false;
}

void VocLyricsAudioProcessorEditor::timerCallback()
{
    if (tapShortcutHeld && ! juce::KeyPress::isKeyCurrentlyDown(juce::KeyPress::spaceKey))
        tapShortcutHeld = false;
    const auto shouldDisplay = manualDisplayMode;
    if (shouldDisplay != displayMode)
    {
        displayMode = shouldDisplay;
        setlist.setVisible(! displayMode);
        editor.setVisible(! displayMode);
        remote.setVisible(! displayMode);
        display.setVisible(displayMode);
        if (displayMode) display.grabKeyboardFocus();
        displayToggle.setButtonText(displayMode ? "Edit lyrics" : "Performance view");
        resized();
    }
    setlist.refresh();
}

void VocLyricsAudioProcessorEditor::reloadSong()
{
    editor.loadFromProcessor();
    editor.focusLyricsMatch(setlist.searchQuery());
    setlist.refresh();
}
