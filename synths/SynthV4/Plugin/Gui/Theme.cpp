#include "Theme.h"

namespace ssv4::gui {

juce::Font font(float size, bool bold) { return juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain)); }

float textWidth(const juce::Font& f, const juce::String& s) { return juce::GlyphArrangement::getStringWidth(f, s); }

Theme::Theme() {
    using namespace juce;
    setColour(PopupMenu::backgroundColourId, colour::panel);
    setColour(PopupMenu::textColourId, colour::text);
    setColour(PopupMenu::headerTextColourId, colour::dim);
    setColour(PopupMenu::highlightedBackgroundColourId, colour::track);
    setColour(PopupMenu::highlightedTextColourId, Colours::white);
    setColour(ComboBox::textColourId, colour::text);
    setColour(Label::textColourId, colour::text);
    setColour(TextEditor::backgroundColourId, colour::screen);
    setColour(TextEditor::textColourId, colour::text);
    setColour(TextEditor::outlineColourId, colour::edge);
    setColour(TextEditor::focusedOutlineColourId, colour::dim);
    setColour(TextEditor::highlightColourId, colour::track);
    setColour(CaretComponent::caretColourId, colour::text);
    setColour(TextButton::buttonColourId, colour::panel);
    setColour(TextButton::textColourOffId, colour::text);
    setColour(TextButton::textColourOnId, colour::text);
    setColour(AlertWindow::backgroundColourId, colour::panel);
    setColour(AlertWindow::textColourId, colour::text);
    setColour(AlertWindow::outlineColourId, colour::edge);
}

void Theme::drawComboBox(juce::Graphics& g, int w, int h, bool down, int, int, int, int, juce::ComboBox& box) {
    const auto r = juce::Rectangle<float>((float) w, (float) h).reduced(0.5f);
    g.setColour(down || box.isMouseOver(true) ? colour::track : colour::screen);
    g.fillRoundedRectangle(r, 3.0f);
    g.setColour(box.hasKeyboardFocus(false) ? colour::dim : colour::edge);
    g.drawRoundedRectangle(r, 3.0f, 1.0f);
    juce::Path arrow;
    const float x = (float) w - 11.0f, y = (float) h * 0.5f;
    arrow.startNewSubPath(x - 3.0f, y - 1.5f);
    arrow.lineTo(x, y + 1.5f);
    arrow.lineTo(x + 3.0f, y - 1.5f);
    g.setColour(colour::dim);
    g.strokePath(arrow, juce::PathStrokeType(1.2f));
}

void Theme::positionComboBoxText(juce::ComboBox& box, juce::Label& label) {
    label.setBounds(5, 0, box.getWidth() - 21, box.getHeight());
    label.setBorderSize({});
    label.setMinimumHorizontalScale(1.0f);
    label.setFont(getComboBoxFont(box));
}

void Theme::drawPopupMenuBackground(juce::Graphics& g, int w, int h) {
    g.fillAll(colour::panel);
    g.setColour(colour::edge);
    g.drawRect(0, 0, w, h);
}

void Theme::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) {
    const auto r = b.getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(over || down ? colour::track : colour::panel);
    g.fillRoundedRectangle(r, 3.0f);
    g.setColour(b.hasKeyboardFocus(false) ? colour::dim : colour::edge);
    g.drawRoundedRectangle(r, 3.0f, 1.0f);
}

} // namespace ssv4::gui
