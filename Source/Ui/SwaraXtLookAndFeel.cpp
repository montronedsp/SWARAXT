// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Ui/SwaraXtLookAndFeel.h"
#include "Ui/SwaraXtPanels.h"
#include "Ui/SwaraXtText.h"

#include "BinaryData.h"

namespace swaraxt::ui {

Typography::Typography()
    : medium_(juce::Typeface::createSystemTypefaceFor(
          BinaryData::AdriaticaNextMedium_ttf, BinaryData::AdriaticaNextMedium_ttfSize)),
      condensedBold_(juce::Typeface::createSystemTypefaceFor(
          BinaryData::AdriaticaNextCondensedBold_ttf, BinaryData::AdriaticaNextCondensedBold_ttfSize))
{
    jassert(medium_ != nullptr && condensedBold_ != nullptr);
}

SwaraXtLookAndFeel::SwaraXtLookAndFeel()
{
    setDefaultSansSerifTypeface(regularFont(12.0f).getTypefacePtr());
    applySkin();
}

juce::Font SwaraXtLookAndFeel::regularFont(float height) const
{
    return typography_->medium(height);
}

void SwaraXtLookAndFeel::applySkin()
{
    setColour(juce::ResizableWindow::backgroundColourId, Palette::background());
    setColour(juce::Label::textColourId, Palette::cream());
    setColour(juce::Slider::textBoxTextColourId, Palette::skin().displayText);
    setColour(juce::Slider::textBoxBackgroundColourId, Palette::panelDeep());
    setColour(juce::Slider::textBoxOutlineColourId, Palette::line());
    setColour(juce::TextButton::buttonColourId, Palette::panelRaised());
    setColour(juce::TextButton::textColourOffId, Palette::mutedText());
    setColour(juce::TextButton::textColourOnId, Palette::cream());
    setColour(juce::ComboBox::backgroundColourId, Palette::skin().comboBackground);
    setColour(juce::ComboBox::outlineColourId, Palette::skin().comboBorder);
    setColour(juce::ComboBox::textColourId, Palette::skin().comboText);
    setColour(juce::ComboBox::arrowColourId, Palette::skin().comboArrow);
    setColour(juce::PopupMenu::backgroundColourId, SkinRegistry::active().id == SkinId::pastel
        ? Palette::skin().comboBackground : Palette::panelRaised());
    const auto popupText = SkinRegistry::active().id == SkinId::pastel
        ? Palette::skin().comboText
        : Palette::cream();
    setColour(juce::PopupMenu::textColourId, popupText);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, Palette::accent().withAlpha(0.35f));
    setColour(juce::PopupMenu::highlightedTextColourId, popupText);
    setColour(juce::CaretComponent::caretColourId, Palette::orange());
}

void SwaraXtLookAndFeel::drawRotarySlider(juce::Graphics& g,
                                         int x,
                                         int y,
                                         int width,
                                         int height,
                                         float sliderPosProportional,
                                         float rotaryStartAngle,
                                         float rotaryEndAngle,
                                         juce::Slider& slider)
{
    auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                         static_cast<float>(width), static_cast<float>(height))
                      .reduced(2.0f);
    const bool large = slider.getProperties().getWithDefault("swaraxtKnobSize", "standard") == "large";
    const float requestedDiameter = static_cast<float>(large ? Layout::knobLarge
                                                              : Layout::knobStandard);
    const float diameter = juce::jmin(requestedDiameter,
                                      juce::jmin(bounds.getWidth(), bounds.getHeight()));
    bounds = bounds.withSizeKeepingCentre(diameter, diameter);

    const float radius = diameter * 0.5f;
    const auto centre = bounds.getCentre();
    const float angle = rotaryStartAngle
        + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

    juce::Path track;
    track.addCentredArc(centre.x, centre.y, radius - 2.0f, radius - 2.0f,
                        0.0f, rotaryStartAngle, rotaryEndAngle, true);
    const float stroke = large ? 3.2f : 2.6f;
    g.setColour(Palette::skin().knobRim.withMultipliedAlpha(0.42f));
    g.strokePath(track, juce::PathStrokeType(stroke));

    juce::Path valueArc;
    valueArc.addCentredArc(centre.x, centre.y, radius - 2.0f, radius - 2.0f,
                           0.0f, rotaryStartAngle, angle, true);
    g.setColour(slider.isEnabled() ? Palette::skin().knobActive : Palette::skin().disabled);
    g.strokePath(valueArc, juce::PathStrokeType(stroke, juce::PathStrokeType::curved,
                                                juce::PathStrokeType::rounded));

    const auto body = bounds.reduced(diameter * 0.18f);
    g.setColour(Palette::skin().knobBody);
    g.fillEllipse(body);
    g.setColour(Palette::skin().knobInner);
    g.fillEllipse(body.reduced(diameter * 0.08f));
    g.setColour(Palette::skin().outline.withMultipliedAlpha(0.9f));
    g.drawEllipse(body, 1.1f);

    // JUCE supplies the normalized rotary position. Both knob sizes share this
    // single forward mapping; no secondary inversion is applied here.
    juce::Path tick;
    const float pointerWidth = large ? 2.8f : 2.3f;
    tick.addRoundedRectangle(-pointerWidth * 0.5f, -radius * 0.70f,
                             pointerWidth, radius * 0.36f, pointerWidth * 0.5f);
    g.setColour(Palette::skin().knobIndicator);
    g.fillPath(tick, juce::AffineTransform::rotation(angle).translated(centre.x, centre.y));
}

void SwaraXtLookAndFeel::drawCallOutBoxBackground(juce::CallOutBox&, juce::Graphics& g,
                                                  const juce::Path& path, juce::Image&)
{
    g.setColour(Palette::panelRaised());
    g.fillPath(path);
    g.setColour(Palette::line());
    g.strokePath(path, juce::PathStrokeType(1.5f));
}

void SwaraXtLookAndFeel::drawButtonBackground(juce::Graphics& g,
                                             juce::Button& button,
                                             const juce::Colour& backgroundColour,
                                             bool shouldDrawButtonAsHighlighted,
                                             bool shouldDrawButtonAsDown)
{
    juce::ignoreUnused(backgroundColour);
    auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
    if (button.getProperties().getWithDefault("swaraxtCompactAction", false))
    {
        const auto ink = Palette::skin().primaryText;
        if (button.getToggleState() || shouldDrawButtonAsHighlighted || shouldDrawButtonAsDown)
        {
            g.setColour(ink.withAlpha(shouldDrawButtonAsDown ? 0.17f : 0.09f));
            g.fillRoundedRectangle(bounds, 4.0f);
        }
        g.setColour(button.hasKeyboardFocus(false) || button.getToggleState()
                        ? Palette::skin().focus : ink.withAlpha(0.28f));
        g.drawRoundedRectangle(bounds, 4.0f, 1.0f);
        return;
    }
    const bool presetNavigation = button.getProperties().getWithDefault(
        "swaraxtPresetNavigation", false);
    const bool secondaryAction = button.getProperties().getWithDefault(
        "swaraxtSecondaryAction", false);
    auto fill = presetNavigation || secondaryAction
        ? Palette::skin().displayBackground
        : (button.getToggleState() ? Palette::accent().withAlpha(0.28f)
                                   : Palette::panelRaised());
    if (shouldDrawButtonAsDown)
        fill = fill.brighter(0.08f);
    else if (shouldDrawButtonAsHighlighted)
        fill = fill.brighter(0.05f);

    const float radius = presetNavigation ? 4.0f : 5.0f;
    g.setColour(fill);
    g.fillRoundedRectangle(bounds, radius);
    g.setColour(button.getToggleState()
                    ? Palette::accent()
                    : ((presetNavigation || secondaryAction)
                           ? Palette::skin().displayBorder.withMultipliedAlpha(
                                 secondaryAction ? 0.72f : 1.0f)
                           : Palette::line()));
    g.drawRoundedRectangle(bounds, radius, 1.0f);
}

void SwaraXtLookAndFeel::drawComboBox(juce::Graphics& g,
                                     int width,
                                     int height,
                                     bool isButtonDown,
                                     int buttonX,
                                     int buttonY,
                                     int buttonW,
                                     int buttonH,
                                     juce::ComboBox& box)
{
    juce::ignoreUnused(buttonX, buttonY, buttonW, buttonH);
    auto bounds = juce::Rectangle<float>(0.5f, 0.5f,
                                         static_cast<float>(width) - 1.0f,
                                         static_cast<float>(height) - 1.0f);
    auto fill = Palette::skin().comboBackground;
    if (isButtonDown)
        fill = fill.brighter(0.10f);
    else if (box.isMouseOver())
        fill = Palette::skin().hover.withAlpha(0.22f).overlaidWith(fill);
    g.setColour(fill);
    g.fillRoundedRectangle(bounds, 4.0f);
    g.setColour(box.hasKeyboardFocus(true) ? Palette::skin().focus
                                            : Palette::skin().comboBorder);
    g.drawRoundedRectangle(bounds, 4.0f, box.hasKeyboardFocus(true) ? 1.5f : 1.0f);

    juce::Path arrow;
    const float cx = bounds.getRight() - 14.0f;
    const float cy = bounds.getCentreY();
    arrow.startNewSubPath(cx - 4.0f, cy - 2.0f);
    arrow.lineTo(cx, cy + 3.0f);
    arrow.lineTo(cx + 4.0f, cy - 2.0f);
    g.setColour(Palette::skin().comboArrow);
    g.strokePath(arrow, juce::PathStrokeType(1.7f, juce::PathStrokeType::curved,
                                             juce::PathStrokeType::rounded));
}

void SwaraXtLookAndFeel::drawLinearSlider(juce::Graphics& g,
                                          int x,
                                          int y,
                                          int width,
                                          int height,
                                          float sliderPos,
                                          float minSliderPos,
                                          float maxSliderPos,
                                          juce::Slider::SliderStyle style,
                                          juce::Slider& slider)
{
    if (style == juce::Slider::TwoValueHorizontal)
    {
        const float yMid = static_cast<float>(y) + static_cast<float>(height) * 0.5f;
        const float zero = static_cast<float>(x) + static_cast<float>(width) * 0.5f;
        g.setColour(Palette::skin().matrixGuide);
        g.fillRoundedRectangle(static_cast<float>(x), yMid - 1.5f, static_cast<float>(width), 3.0f, 1.5f);
        g.setColour(Palette::accent());
        g.fillRoundedRectangle(minSliderPos, yMid - 2.0f, maxSliderPos - minSliderPos, 4.0f, 2.0f);
        g.fillEllipse(minSliderPos - 4.0f, yMid - 4.0f, 8.0f, 8.0f);
        g.fillEllipse(maxSliderPos - 4.0f, yMid - 4.0f, 8.0f, 8.0f);
        g.setColour(Palette::mutedText());
        g.drawLine(zero, yMid - 6.0f, zero, yMid + 6.0f, 1.0f);
        return;
    }
    if (style != juce::Slider::LinearHorizontal)
    {
        juce::LookAndFeel_V4::drawLinearSlider(g, x, y, width, height, sliderPos,
                                               minSliderPos, maxSliderPos, style, slider);
        return;
    }

    const float centre = 0.5f * (minSliderPos + maxSliderPos);
    const float trackY = static_cast<float>(y) + static_cast<float>(height) * 0.5f;
    const auto left = juce::jmin(centre, sliderPos);
    const auto right = juce::jmax(centre, sliderPos);

    g.setColour(Palette::skin().matrixGuide);
    g.fillRoundedRectangle(static_cast<float>(x), trackY - 1.5f,
                           static_cast<float>(width), 3.0f, 1.5f);
    g.setColour(sliderPos < centre ? Palette::skin().matrixAmountNegative
                                   : Palette::skin().matrixAmountPositive);
    g.fillRoundedRectangle(left, trackY - 2.0f, right - left, 4.0f, 2.0f);
    const bool modulationDepth = dynamic_cast<SwaraXtDepthSlider*>(slider.getParentComponent()) != nullptr;
    if (modulationDepth && slider.getValue() == 0.0)
        g.setColour(Palette::skin().matrixText);
    g.fillEllipse(sliderPos - 4.0f, trackY - 4.0f, 8.0f, 8.0f);
    g.setColour(modulationDepth ? Palette::skin().matrixText
                               : Palette::skin().matrixText.withAlpha(0.8f));
    g.drawVerticalLine(static_cast<int>(std::round(centre)), trackY - 6.0f, trackY + 6.0f);
}

void SwaraXtLookAndFeel::positionComboBoxText(juce::ComboBox& box, juce::Label& label)
{
    label.setBounds(box.getLocalBounds().reduced(0, 1).withTrimmedLeft(6).withTrimmedRight(22));
    label.setBorderSize({});
    label.setJustificationType(juce::Justification::centredLeft);
    setTextRole(label, textRole(box, TextRole::comboValue));
    label.setFont(getComboBoxFont(box));
}

juce::Font SwaraXtLookAndFeel::getComboBoxFont(juce::ComboBox& box)
{
    return font(textRole(box, TextRole::comboValue));
}

juce::PopupMenu::Options SwaraXtLookAndFeel::getOptionsForComboBoxPopupMenu(
    juce::ComboBox& box, juce::Label& label)
{
    return juce::PopupMenu::Options().withTargetComponent(&box)
        .withItemThatMustBeVisible(box.getSelectedId())
        .withInitiallySelectedItem(box.getSelectedId())
        .withMinimumWidth(juce::jmax(210, box.getWidth()))
        .withMaximumNumColumns(1)
        .withStandardItemHeight(juce::jmax(24, label.getHeight()));
}

juce::Font SwaraXtLookAndFeel::getPopupMenuFont()
{
    return font(TextRole::presetName);
}

void SwaraXtLookAndFeel::drawPopupMenuSectionHeader(juce::Graphics& g,
    const juce::Rectangle<int>& area, const juce::String& text)
{
    g.setColour(findColour(juce::PopupMenu::textColourId));
    singleLineText(font(TextRole::sectionHeader), text, area.toFloat().reduced(8.0f, 0.0f),
                   juce::Justification::centredLeft).draw(g);
}

void SwaraXtLookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& button,
                                        bool highlighted, bool down)
{
    const auto typeface = font(TextRole::actionText);
    const float tickWidth = typeface.getHeight() * 1.1f;
    drawTickBox(g, button, 4.0f, (static_cast<float>(button.getHeight()) - tickWidth) * 0.5f,
                tickWidth, tickWidth, button.getToggleState(), button.isEnabled(), highlighted, down);
    g.setColour(button.findColour(juce::ToggleButton::textColourId)
                    .withMultipliedAlpha(button.isEnabled() ? 1.0f : 0.5f));
    singleLineText(typeface, button.getButtonText(),
                   button.getLocalBounds().toFloat().withTrimmedLeft(tickWidth + 10.0f)
                       .withTrimmedRight(2.0f), juce::Justification::centredLeft).draw(g);
}

void SwaraXtLookAndFeel::drawLabel(juce::Graphics& g, juce::Label& label)
{
    g.fillAll(label.findColour(juce::Label::backgroundColourId));
    if (!label.isBeingEdited())
    {
        const auto font = getLabelFont(label);
        g.setColour(label.findColour(juce::Label::textColourId).withMultipliedAlpha(label.isEnabled() ? 1.0f : 0.5f));
        auto area = label.getLocalBounds().toFloat();
        const auto border = label.getBorderSize();
        area = area.withTrimmedLeft(static_cast<float>(border.getLeft()))
                   .withTrimmedRight(static_cast<float>(border.getRight()));
        if (label.getText().containsChar('\n'))
        {
            g.setFont(font);
            g.drawFittedText(label.getText(), area.toNearestInt(), label.getJustificationType(),
                             juce::jmax(1, static_cast<int>(area.getHeight() / font.getHeight())));
        }
        else
            singleLineText(font, label.getText(), area, label.getJustificationType()).draw(g);
    }
    g.setColour(label.findColour(juce::Label::outlineColourId));
    g.drawRect(label.getLocalBounds());
}

juce::Rectangle<int> SwaraXtLookAndFeel::getTooltipBounds(const juce::String& text,
    juce::Point<int> position, juce::Rectangle<int> parent)
{
    juce::AttributedString attributed;
    attributed.append(text, font(TextRole::aboutBody), Palette::skin().displayText);
    juce::TextLayout layout;
    layout.createLayout(attributed, 300.0f);
    return juce::Rectangle<int>(position.x + 12, position.y + 18,
        static_cast<int>(std::ceil(layout.getWidth())) + 16,
        static_cast<int>(std::ceil(layout.getHeight())) + 12).constrainedWithin(parent);
}

void SwaraXtLookAndFeel::drawTooltip(juce::Graphics& g, const juce::String& text,
                                    int width, int height)
{
    g.fillAll(Palette::panelDeep());
    g.setColour(Palette::line());
    g.drawRect(0, 0, width, height);
    juce::AttributedString attributed;
    attributed.append(text, font(TextRole::aboutBody), Palette::skin().displayText);
    juce::TextLayout layout;
    layout.createLayout(attributed, 300.0f);
    layout.draw(g, { 8.0f, 6.0f, static_cast<float>(width) - 16.0f,
                    static_cast<float>(height) - 12.0f });
}

void SwaraXtLookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& button, bool, bool)
{
    const bool displayAction = button.getProperties().getWithDefault("swaraxtPresetNavigation", false)
        || button.getProperties().getWithDefault("swaraxtSecondaryAction", false);
    const auto text = displayAction ? Palette::skin().displayText
        : button.findColour(button.getToggleState() ? juce::TextButton::textColourOnId
                                                   : juce::TextButton::textColourOffId);
    g.setColour(text.withMultipliedAlpha(button.isEnabled() ? 1.0f : 0.5f));
    singleLineText(getTextButtonFont(button, button.getHeight()), button.getButtonText(),
                   button.getLocalBounds().toFloat().reduced(3.0f, 0.0f),
                   juce::Justification::centred).draw(g);
}

juce::Font SwaraXtLookAndFeel::getLabelFont(juce::Label& label)
{
    const auto fallback = dynamic_cast<juce::Slider*>(label.getParentComponent()) != nullptr
        ? TextRole::numericValue : TextRole::parameterLabel;
    return font(textRole(label, fallback));
}

juce::Font SwaraXtLookAndFeel::getTextButtonFont(juce::TextButton& button, int buttonHeight)
{
    const auto typeface = font(textRole(button, TextRole::actionText));
    return typeface.withHeight(juce::jmin(typeface.getHeight(), static_cast<float>(buttonHeight)));
}

}  // namespace swaraxt::ui
