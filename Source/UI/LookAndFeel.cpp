#include "LookAndFeel.h"

namespace voclyrics
{
LookAndFeel::LookAndFeel()
{
    setColour(juce::ResizableWindow::backgroundColourId, juce::Colour(0xff0a1018));
    setColour(juce::Label::textColourId, juce::Colour(0xffeaf0f7));
    setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff111a26));
    setColour(juce::TextEditor::textColourId, juce::Colour(0xfff4f7fb));
    setColour(juce::TextEditor::outlineColourId, juce::Colour(0xff34475d));
    setColour(juce::TextEditor::focusedOutlineColourId, juce::Colour(0xff5be2b5));
    setColour(juce::TextButton::buttonColourId, juce::Colour(0xff1a2838));
    setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff1b6a59));
    setColour(juce::TextButton::textColourOffId, juce::Colour(0xffe9f1f8));
    setColour(juce::TextButton::textColourOnId, juce::Colour(0xfff3fffb));
    setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff121d2a));
    setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff35485f));
    setColour(juce::ComboBox::arrowColourId, juce::Colour(0xff5be2b5));
    setColour(juce::Slider::trackColourId, juce::Colour(0xff5be2b5));
    setColour(juce::Slider::thumbColourId, juce::Colour(0xffdffcf2));
    setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xfff4f7fb));
    setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(0xff111a26));
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colour(0xff34475d));
}
}
