// AutoDrums 2.0 – UI (99Hertz family look: brushed panel, knurled dials, lit keys, LED screens)
#include "PluginEditor.h"
#include "UI/Look.h"

// ── ProPanel ──────────────────────────────────────────────────────────────────
static void styleBox (juce::TextEditor& t, const juce::String& placeholder)
{
    t.setColour (juce::TextEditor::backgroundColourId, Pal::screen);
    t.setColour (juce::TextEditor::textColourId, Pal::accent);
    t.setColour (juce::TextEditor::outlineColourId, Pal::lampOff);
    t.setColour (juce::TextEditor::focusedOutlineColourId, Pal::accent);
    t.setColour (juce::CaretComponent::caretColourId, Pal::accent);
    t.setFont (Fonts::led (15.0f, 0.02f));
    t.setTextToShowWhenEmpty (placeholder, Pal::silkLo);
    t.setIndents (10, 10);
    t.setSelectAllWhenFocused (true);
}

ProPanel::ProPanel (AutoDrumsAudioProcessor& p) : proc (p)
{
    styleBox (emailBox, "you@email.com");
    styleBox (keyBox, "99HZ-...");
    subscribe.setColour (juce::ToggleButton::textColourId, Pal::silkMid);
    subscribe.setColour (juce::ToggleButton::tickColourId, Pal::accent);
    subscribe.setColour (juce::ToggleButton::tickDisabledColourId, Pal::silkLo);
    for (auto* c : std::initializer_list<juce::Component*> { &emailBox, &keyBox, &subscribe, &trialButton, &unlockButton, &buyButton, &closeButton,
                                                             &activateButton, &moveButton })
        addAndMakeVisible (c);
    activateButton.getProperties().set ("lit", true);
    buyButton.getProperties().set ("lit", true);
    trialButton.getProperties().set ("lit", true);

    closeButton.onClick = [this] { setVisible (false); };
    buyButton.onClick = []
    {
        juce::URL ("https://99hertz.com/autodrums?utm_source=plugin&utm_medium=autodrums&utm_campaign=upgrade").launchInDefaultBrowser();
    };
    // UNLOCK: a trial key is saved at once; a pro key activates this computer first (needs the internet once).
    unlockButton.onClick = [this]
    {
        busy = true; message = "ACTIVATING..."; messageIsError = false; refresh();
        juce::Component::SafePointer<ProPanel> safe (this);
        proc.licence.unlock (keyBox.getText(), [safe] (hz::LicenceInfo info, juce::String error)
        {
            if (safe == nullptr) return;
            if (error.isEmpty() && info.unlocked()) safe->keyBox.clear();
            safe->licenceResult (error, info.kind == hz::LicenceInfo::pro ? "UNLOCKED. THANK YOU!" : "TRIAL UNLOCKED");
        });
    };
    activateButton.onClick = [this]
    {
        busy = true; message = "ACTIVATING..."; messageIsError = false; refresh();
        juce::Component::SafePointer<ProPanel> safe (this);
        proc.licence.activate ([safe] (hz::LicenceInfo, juce::String error)
        {
            if (safe != nullptr) safe->licenceResult (error, "ACTIVATED. THANK YOU!");
        });
    };
    moveButton.onClick = [this]
    {
        busy = true; message = "MOVING..."; messageIsError = false; refresh();
        juce::Component::SafePointer<ProPanel> safe (this);
        proc.licence.deactivate ([safe] (hz::LicenceInfo, juce::String error)
        {
            if (safe != nullptr) safe->licenceResult (error, "DONE. PASTE YOUR KEY ON THE OTHER COMPUTER");
        });
    };
    trialButton.onClick = [this]
    {
        const auto email = emailBox.getText().trim();
        if (! email.containsChar ('@') || ! email.fromFirstOccurrenceOf ("@", false, false).containsChar ('.'))
        {
            message = "ENTER YOUR EMAIL TO START THE TRIAL"; messageIsError = true; refresh(); return;
        }
        busy = true; message = "STARTING YOUR TRIAL..."; messageIsError = false; refresh();
        juce::Component::SafePointer<ProPanel> safe (this);
        proc.licence.requestTrial (email, subscribe.getToggleState(), [safe] (hz::LicenceInfo info, juce::String error)
        {
            if (safe == nullptr) return;
            safe->busy = false;
            if (info.unlocked())
            {
                safe->proc.setLicenceInfo (info);
                safe->message = "EVERYTHING UNLOCKED FOR 7 DAYS. YOUR KEY IS ON ITS WAY BY EMAIL.";
                safe->messageIsError = false;
                if (safe->onLicenceChanged) safe->onLicenceChanged();
            }
            else { safe->message = error.toUpperCase(); safe->messageIsError = true; }
            safe->refresh();
        });
    };
}

// After any licence request: re-read what's saved (the truth for this instance), then say how it went.
void ProPanel::licenceResult (const juce::String& error, const juce::String& okMessage)
{
    busy = false;
    proc.setLicenceInfo (proc.licence.check());
    message = error.isNotEmpty() ? error.toUpperCase() : okMessage;
    messageIsError = error.isNotEmpty();
    if (onLicenceChanged) onLicenceChanged();
    refresh();
}

void ProPanel::setMessage (const juce::String& text, bool isError)
{
    message = text; messageIsError = isError;
    refresh();
}



void ProPanel::show (const juce::String& why)
{
    reason = why; message = {}; messageIsError = false;
    refresh();
    setVisible (true);
    toFront (true);
}

juce::Rectangle<int> ProPanel::card() const { return getLocalBounds().withSizeKeepingCentre (620, 478); }

void ProPanel::refresh()
{
    const auto k = proc.licenceInfo.kind;
    const bool canTrial = k == hz::LicenceInfo::none || k == hz::LicenceInfo::invalid;
    const bool isPro = k == hz::LicenceInfo::pro;
    const bool needsAct = k == hz::LicenceInfo::needsActivation;
    emailBox.setVisible (canTrial); subscribe.setVisible (canTrial); trialButton.setVisible (canTrial);
    keyBox.setVisible (! isPro && ! needsAct); unlockButton.setVisible (! isPro && ! needsAct); buyButton.setVisible (! isPro && ! needsAct);
    activateButton.setVisible (needsAct); moveButton.setVisible (isPro);
    for (auto* b : { &trialButton, &unlockButton, &activateButton, &moveButton }) b->setEnabled (! busy);
    getProperties().set ("hzMessage", message);
    trialButton.setButtonText (busy ? "STARTING..." : "START 7-DAY FREE TRIAL");
    resized();
    repaint();
}

void ProPanel::resized()
{
    const auto c = card();
    const int x = c.getX() + 36, w = c.getWidth() - 72;
    emailBox.setBounds (x, c.getY() + 244, w - 232, 38);
    trialButton.setBounds (x + w - 220, c.getY() + 240, 220, 46);
    subscribe.setBounds (x - 4, c.getY() + 286, 260, 24);
    keyBox.setBounds (x, c.getY() + 342, w - 232, 38);
    unlockButton.setBounds (x + w - 220, c.getY() + 338, 220, 46);
    buyButton.setBounds (x, c.getBottom() - 62, 220, 46);
    closeButton.setBounds (x + w - 120, c.getBottom() - 62, 120, 46);
    activateButton.setBounds (x, c.getY() + 240, 280, 46);
    moveButton.setBounds (x, c.getBottom() - 62, 270, 46);
}

void ProPanel::mouseDown (const juce::MouseEvent& e)
{
    if (! card().contains (e.getPosition())) setVisible (false);
}

void ProPanel::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.62f));
    const auto c = card().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (c.translated (0, 8.0f).expanded (4.0f), 12.0f);
    g.setGradientFill (juce::ColourGradient (Pal::panelTop.brighter (0.04f), 0, c.getY(), Pal::panelBot, 0, c.getBottom(), false));
    g.fillRoundedRectangle (c, 10.0f);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawRoundedRectangle (c.reduced (0.5f), 10.0f, 1.0f);

    const float x = c.getX() + 36.0f, w = c.getWidth() - 72.0f;
    g.setFont (Fonts::silkSemi (12.0f, 0.34f));
    g.setColour (juce::Colour (0xffa9adb3));
    g.drawText ("99HERTZ", juce::Rectangle<float> (x, c.getY() + 24.0f, w, 14.0f), juce::Justification::centredLeft);
    const auto titleFont = Fonts::silkBold (28.0f, 0.06f);
    g.setFont (titleFont);
    g.setColour (Pal::silk);
    g.drawText ("AUTODRUMS", juce::Rectangle<float> (x, c.getY() + 38.0f, w, 34.0f), juce::Justification::centredLeft);
    if (! proc.licenceInfo.isProKey())
    {
        g.setColour (Pal::accent);
        g.drawText ("UPGRADE", juce::Rectangle<float> (x + textWidth (titleFont, "AUTODRUMS") + 9.0f, c.getY() + 38.0f, 160.0f, 34.0f), juce::Justification::centredLeft);
    }

    const auto k = proc.licenceInfo.kind;
    juce::String sub = reason;
    if (k == hz::LicenceInfo::trial)             sub = "TRIAL: " + proc.licenceInfo.daysLeftText();
    else if (k == hz::LicenceInfo::trialExpired) sub = "YOUR FREE TRIAL HAS ENDED";
    else if (proc.licenceInfo.isProKey())        sub = proc.licenceInfo.licensedText();
    else if (sub.isEmpty())                      sub = "TRY EVERYTHING FREE FOR 7 DAYS";
    g.setFont (Fonts::led (14.0f, 0.08f));
    glowText (g, sub, { x, c.getY() + 78.0f, w, 18.0f }, juce::Justification::centredLeft, k == hz::LicenceInfo::trialExpired ? Pal::warn : Pal::accent);

    g.setFont (Fonts::silkMed (16.0f, 0.03f));
    for (int i = 0; i < ad::numUpgradeLines; ++i)
    {
        const float y = c.getY() + 106.0f + i * 22.0f;
        g.setColour (Pal::accent);
        g.fillEllipse (x + 1.0f, y + 7.0f, 6.0f, 6.0f);
        g.setColour (Pal::silk);
        g.drawText (ad::upgradeLines[i], juce::Rectangle<float> (x + 16.0f, y, w - 16.0f, 20.0f), juce::Justification::centredLeft);
    }

    g.setFont (Fonts::silkSemi (12.5f, 0.16f));
    g.setColour (Pal::silkMid);
    if (k == hz::LicenceInfo::none || k == hz::LicenceInfo::invalid)
        g.drawText ("NO CARD NEEDED. AFTER 7 DAYS IT GOES BACK TO FREE.", juce::Rectangle<float> (x, c.getY() + 222.0f, w, 14.0f), juce::Justification::centredLeft);
    if (k == hz::LicenceInfo::needsActivation)
        g.drawText ("YOUR KEY IS SAVED. ONE CLICK TO ACTIVATE THIS COMPUTER.", juce::Rectangle<float> (x, c.getY() + 222.0f, w, 14.0f), juce::Justification::centredLeft);
    if (! proc.licenceInfo.isProKey())
        g.drawText ("ALREADY UPGRADED? PASTE YOUR KEY", juce::Rectangle<float> (x, c.getY() + 324.0f, w, 14.0f), juce::Justification::centredLeft);

    if (message.isNotEmpty())
    {
        const bool longMsg = message.length() > 70;   // e.g. the server's "already in use on <computer>" message
        g.setFont (Fonts::led (longMsg ? 11.5f : 13.0f, 0.04f));
        g.setColour (messageIsError ? Pal::warn : Pal::accent);
        g.drawFittedText (message, juce::Rectangle<int> ((int) x, (int) c.getBottom() - (longMsg ? 93 : 86), (int) w, longMsg ? 30 : 18),
                          juce::Justification::centredLeft, longMsg ? 2 : 1);
    }
}


// ── Lane grid ────────────────────────────────────────────────────────────────
LaneGrid::LaneGrid (AutoDrumsAudioProcessorEditor& e) : ed (e) {}

juce::Rectangle<float> LaneGrid::cellRect (int row, int step) const
{
    const float x = (float) nameW + step * cellW - (float) scrollX;
    return { x + 1.0f, (float) (headerH + row * rowH) + 2.0f, cellW - 2.0f, (float) rowH - 4.0f };
}

void LaneGrid::paint (juce::Graphics& g)
{
    auto& p = ed.proc;
    const int steps = bars * DrumEngine::stepsPerBar;
    const bool unlocked = p.unlocked.load();

    // grid (clipped right of the names)
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (nameW, 0, getWidth() - nameW, getHeight());
        g.setFont (Fonts::silkSemi (11.0f, 0.2f));
        for (int b = 0; b < bars; ++b)
        {
            const float x = nameW + b * DrumEngine::stepsPerBar * cellW - scrollX;
            g.setColour (Pal::silkLo);
            g.drawText ("BAR " + juce::String (b + 1), juce::Rectangle<float> (x + 2.0f, 0.0f, 80.0f, (float) headerH - 4.0f), juce::Justification::centredLeft);
            if (b > 0)
            {   // a clear line where each bar starts
                g.setColour (Pal::accent.withAlpha (0.9f));
                g.fillRect (x - 2.0f, 2.0f, 3.0f, (float) headerH - 2.0f + (float) lanes.size() * rowH);
            }
        }
        for (int r = 0; r < (int) lanes.size(); ++r)
        {
            const auto lane = lanes[(size_t) r];
            const bool locked = p.laneLocked (lane);
            for (int s = 0; s < steps; ++s)
            {
                auto c = cellRect (r, s);
                if (c.getRight() < nameW || c.getX() > getWidth()) continue;
                const auto st = p.getStep (lane, s);
                const bool beat = (s / 4) % 2 == 0;
                g.setColour (s == playStep ? juce::Colour (0xff3b3d42) : (beat ? Pal::cellBeat : Pal::cell));
                g.fillRoundedRectangle (c, 3.0f);
                if (liveLit ((int) lane, s) && ! locked)
                {   // MIDI IN: a hit coming in lights its cell (pattern hit there or not), as bright as its velocity
                    const auto col = LaneCol::forLane ((int) lane);
                    const float v = juce::jlimit (0.12f, 1.0f, liveVel[(size_t) lane]);
                    g.setColour (col.withAlpha (0.35f * v));
                    g.fillRoundedRectangle (c.expanded (2.0f), 4.0f);
                    g.setColour (col.brighter (0.6f).withAlpha (v));
                    g.fillRoundedRectangle (c.reduced (1.0f), 2.5f);
                }
                else if (st.active)
                {
                    const auto col = locked ? Pal::silkLo : LaneCol::forLane ((int) lane);
                    if (s == playStep && ! locked && ! midiIn)
                    {   // the hit playing right now lights up
                        g.setColour (col.withAlpha (0.35f));
                        g.fillRoundedRectangle (c.expanded (2.0f), 4.0f);
                        g.setColour (col.brighter (0.6f));
                        g.fillRoundedRectangle (c.reduced (1.0f), 2.5f);
                    }
                    else
                    {   // the fade IS the velocity (Sam, 1 Dec): 70% looks 70%, only 127 = full colour
                        const float v = juce::jlimit (0.0f, 1.0f, st.velocity);
                        g.setColour (col.withAlpha (juce::jmax (0.12f, v)));   // (a very soft hit stays just visible)
                        g.fillRoundedRectangle (c.reduced (2.0f), 2.5f);
                        if (r == velRow && s == velStep)
                        {
                            g.setColour (Pal::silk);
                            g.setFont (Fonts::silkBold (10.0f, 0.0f));
                            g.drawText (juce::String (juce::roundToInt (st.velocity * 127.0f)), c, juce::Justification::centred);
                        }
                    }
                }
                g.setColour (juce::Colours::black.withAlpha (0.6f));
                g.drawRoundedRectangle (c, 3.0f, 1.0f);
            }
            if (p.isLaneKept ((int) lane))
            {   // locked lane: a green line under its row
                g.setColour (Pal::accent.withAlpha (0.35f));
                g.fillRect ((float) nameW, (float) (headerH + (r + 1) * rowH) - 2.0f, (float) getWidth() - nameW, 1.5f);
            }
            if (locked)
            {
                g.setColour (Pal::panelBot.withAlpha (0.45f));
                g.fillRect ((float) nameW, (float) (headerH + r * rowH), (float) getWidth() - nameW, (float) rowH);
            }
        }
    }

    // names, lane lock, S / M
    for (int r = 0; r < (int) lanes.size(); ++r)
    {
        const auto lane = lanes[(size_t) r];
        const int y = headerH + r * rowH;
        const bool sel = lane == ed.getSelectedLane();
        const bool locked = p.laneLocked (lane);
        auto row = juce::Rectangle<float> (0.0f, (float) y + 2.0f, (float) nameW - 6.0f, (float) rowH - 4.0f);
        const auto lc = locked ? Pal::silkLo : LaneCol::forLane ((int) lane);
        g.setColour (sel ? lc.withAlpha (0.16f) : juce::Colour (0xff1b1c1f));
        g.fillRoundedRectangle (row, 4.0f);
        g.setColour (lc.withAlpha (sel ? 1.0f : 0.75f));   // every lane wears its colour on the left edge
        g.fillRoundedRectangle (row.withWidth (sel ? 4.0f : 3.0f), 1.5f);
        if (r == dropRow) { g.setColour (Pal::accent); g.drawRoundedRectangle (row, 4.0f, 1.5f); }
        // the lane lock (was KEEP): RANDOM, MUTATE, FILLS, presets, SHUFFLE KIT and RANDOM SOUNDS leave a locked lane alone
        const bool kept = p.isLaneKept ((int) lane);
        if (kept)
        {
            g.setColour (Pal::accent.withAlpha (0.9f));
            g.drawRoundedRectangle (row, 4.0f, 1.5f);
        }
        padlock (g, { row.getX() + 8.0f, row.getCentreY() - 7.0f, 10.0f, 13.0f },
                 kept ? Pal::accent : Pal::silkLo.withAlpha (0.45f), ! kept);
        g.setFont (Fonts::silkSemi (rowH > 30 ? 20.0f : 14.0f, 0.12f));
        g.setColour (locked ? Pal::silkLo : (sel ? lc.brighter (0.25f) : lc.interpolatedWith (Pal::silk, 0.45f)));
        g.drawFittedText (p.laneTitle (lane).toUpperCase(), row.withTrimmedLeft (24.0f).withWidth (rowH > 30 ? 96.0f : 84.0f).toNearestInt(),
                          juce::Justification::centredLeft, 1, 0.7f);
        {   // × at the end of every lane removes it (Sam, 1 Dec: nobody finds right-click)
            auto k = juce::Rectangle<float> (row.getRight() - 23.0f, row.getY() + 3.0f, 20.0f, row.getHeight() - 6.0f);
            g.setColour (juce::Colour (0xff222326));
            g.fillRoundedRectangle (k, 3.0f);
            auto c = k.withSizeKeepingCentre (8.0f, 8.0f);
            juce::Path x; x.startNewSubPath (c.getTopLeft()); x.lineTo (c.getBottomRight()); x.startNewSubPath (c.getTopRight()); x.lineTo (c.getBottomLeft());
            g.setColour (Pal::silkLo.withAlpha (0.85f));
            g.strokePath (x, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        if (locked) padlock (g, { row.getX() + 100.0f, row.getY() + 5.0f, 9.0f, 11.0f }, Pal::silkLo);
        auto key = [&] (const char* t, float x, bool on, juce::Colour col)
        {
            auto k = juce::Rectangle<float> (x, row.getY() + 3.0f, 20.0f, row.getHeight() - 6.0f);
            g.setColour (on ? col.withAlpha (0.25f) : juce::Colour (0xff222326));   // quiet unless on
            g.fillRoundedRectangle (k, 3.0f);
            g.setColour (on ? col : Pal::silkLo.withAlpha (0.55f));
            g.setFont (Fonts::silkBold (12.0f, 0.0f));
            g.drawText (t, k, juce::Justification::centred);
        };
        // dice: a new roll for this lane only
        {
            auto k = juce::Rectangle<float> (row.getRight() - 92.0f, row.getY() + 3.0f, 20.0f, row.getHeight() - 6.0f);
            g.setColour (juce::Colour (0xff222326));
            g.fillRoundedRectangle (k, 3.0f);
            g.setColour (Pal::silkLo.withAlpha (0.75f));
            auto d = k.withSizeKeepingCentre (11.0f, 11.0f);
            g.drawRoundedRectangle (d, 2.0f, 1.0f);
            for (auto pt : { juce::Point<float> (0.28f, 0.28f), { 0.72f, 0.72f }, { 0.5f, 0.5f } })
                g.fillEllipse (d.getX() + d.getWidth() * pt.x - 1.2f, d.getY() + d.getHeight() * pt.y - 1.2f, 2.4f, 2.4f);
        }
        key ("S", row.getRight() - 69.0f, p.isLaneSoloed ((int) lane), Pal::accent);
        key ("M", row.getRight() - 46.0f, p.isLaneMuted ((int) lane), Pal::warn);
    }

    if (flashText.isNotEmpty() && juce::Time::getMillisecondCounter() < flashUntil)
    {   // the lock message, bottom of the grid
        g.setFont (Fonts::silkBold (12.0f, 0.1f));
        const float w = juce::jmin ((float) getWidth() - 16.0f, (float) textWidth (Fonts::silkBold (12.0f, 0.1f), flashText) + 28.0f);
        auto b = juce::Rectangle<float> (0, 0, w, 26.0f).withCentre ({ (float) getWidth() * 0.5f, (float) getHeight() - 20.0f });
        g.setColour (juce::Colour (0xf0101113));
        g.fillRoundedRectangle (b, 5.0f);
        g.setColour (Pal::accent);
        g.drawRoundedRectangle (b, 5.0f, 1.2f);
        g.drawFittedText (flashText, b.reduced (10.0f, 0).toNearestInt(), juce::Justification::centred, 1, 0.8f);
    }
}

void LaneGrid::mouseDown (const juce::MouseEvent& e)
{
    const int r = rowAt (e.y);
    if (r < 0) return;
    const auto lane = lanes[(size_t) r];
    auto& p = ed.proc;
    if (e.x < nameW && e.mods.isPopupMenu()) { laneMenu (r); return; }
    if (e.x < nameW)
    {
        const float right = (float) nameW - 6.0f;
        if (e.x >= right - 69 && e.x < right - 49) { p.toggleSoloLane ((int) lane); repaint(); return; }
        if (e.x >= right - 46 && e.x < right - 26) { p.toggleMuteLane ((int) lane); repaint(); return; }
        if (e.x >= right - 23 && e.x < right - 3)  { ed.removeLane (lane); return; }
        if (e.x >= right - 92 && e.x < right - 72)
        {
            if (p.laneLocked (lane)) { ed.openPro ("RIM, SHAKER AND TOM ARE IN THE UPGRADE"); return; }
            p.rollLane (lane); ed.laneChanged(); return;
        }
        if (e.x < 24) { toggleLaneLock (lane); return; }
        ed.selectLane (lane);
        if (p.laneLocked (lane)) ed.openPro ("RIM, SHAKER AND TOM ARE IN THE UPGRADE");
        return;
    }
    const int step = (int) ((e.x - nameW + scrollX) / cellW);
    if (step < 0 || step >= bars * DrumEngine::stepsPerBar) return;
    if (p.laneLocked (lane)) { ed.openPro ("RIM, SHAKER AND TOM ARE IN THE UPGRADE"); return; }
    if (lane != ed.getSelectedLane()) ed.selectLane (lane);
    if ((e.mods.isAltDown() || e.mods.isPopupMenu()) && p.getStep (lane, step).active)
    {   // velocity: drag up = louder, down = quieter
        velRow = r; velStep = step; velStart = p.getStep (lane, step).velocity;
        repaint();
        return;
    }
    if (e.mods.isPopupMenu()) return;
    paintRow = r;
    paintValue = ! p.getStep (lane, step).active;
    p.setStep (lane, step, paintValue);
    repaint();
}

void LaneGrid::mouseDrag (const juce::MouseEvent& e)
{
    if (velRow >= 0)
    {
        ed.proc.setStepVelocity (lanes[(size_t) velRow], velStep, velStart - (float) e.getDistanceFromDragStartY() / 120.0f);
        repaint();
        return;
    }
    if (paintRow < 0 || e.x < nameW) return;
    const int step = (int) ((e.x - nameW + scrollX) / cellW);
    if (step < 0 || step >= bars * DrumEngine::stepsPerBar) return;
    ed.proc.setStep (lanes[(size_t) paintRow], step, paintValue);
    repaint();
}

void LaneGrid::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    const float d = std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY;
    if (onScroll && d != 0.0f) onScroll (d);
}

void LaneGrid::laneMenu (int r)
{
    if (r < 0 || r >= (int) lanes.size()) return;
    const auto lane = lanes[(size_t) r];
    juce::PopupMenu m;
    m.addSectionHeader (ed.proc.laneTitle (lane).toUpperCase());
    m.addItem (4, ed.proc.isLaneKept ((int) lane) ? "Unlock" : "Lock (RANDOM, FILLS, SHUFFLE KIT leave it alone)");
    m.addItem (1, "Rename");
    m.addItem (2, "Clear its hits");
    m.addItem (3, "Remove lane");
    juce::Component::SafePointer<LaneGrid> safe (this);
    m.setLookAndFeel (&getLookAndFeel());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (juce::Rectangle<int> (0, headerH + r * rowH, nameW, rowH))),
                     [safe, r, lane] (int res)
    {
        if (safe == nullptr) return;
        if (res == 1) safe->renameLane (r);
        else if (res == 2) { safe->ed.proc.clearLane (lane); safe->ed.laneChanged(); }
        else if (res == 3) safe->ed.removeLane (lane);
        else if (res == 4) safe->toggleLaneLock (lane);
    });
}

void LaneGrid::toggleLaneLock (DrumLane lane)
{
    auto& p = ed.proc;
    p.toggleKeepLane ((int) lane);
    const auto name = p.laneTitle (lane).toUpperCase();
    flash (p.isLaneKept ((int) lane) ? name + " LOCKED: RANDOM, MUTATE, FILLS, PRESETS AND SHUFFLE KIT LEAVE IT ALONE"
                                     : name + " UNLOCKED");
}

void LaneGrid::flash (const juce::String& text)
{
    flashText = text;
    flashUntil = juce::Time::getMillisecondCounter() + 2600;
    repaint();
    juce::Component::SafePointer<LaneGrid> safe (this);
    juce::Timer::callAfterDelay (2700, [safe] { if (safe != nullptr) safe->repaint(); });
}

void LaneGrid::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int r = rowAt (e.y);
    if (r < 0) return;
    const float right = (float) nameW - 6.0f;
    if (e.x >= 22 && e.x < right - 95) { renameLane (r); return; }
}

void LaneGrid::renameLane (int r)
{
    if (r < 0 || r >= (int) lanes.size()) return;
    const auto lane = lanes[(size_t) r];
    nameEditor = std::make_unique<juce::TextEditor>();
    auto* t = nameEditor.get();
    t->setFont (Fonts::silkSemi (rowH > 30 ? 18.0f : 13.0f, 0.06f));
    t->setColour (juce::TextEditor::backgroundColourId, Pal::screen);
    t->setColour (juce::TextEditor::textColourId, Pal::accent);
    t->setColour (juce::TextEditor::outlineColourId, Pal::accent);
    t->setColour (juce::TextEditor::focusedOutlineColourId, Pal::accent);
    t->setIndents (4, 2);
    t->setInputRestrictions (24);
    t->setText (ed.proc.laneTitle (lane), false);
    t->setTextToShowWhenEmpty (AutoDrumsAudioProcessor::laneName (lane) + " (empty = default name)", Pal::silkLo);
    t->setBounds (22, headerH + r * rowH + 3, nameW - 6 - 22 - 98, rowH - 6);
    addAndMakeVisible (t);
    t->selectAll();
    t->grabKeyboardFocus();
    juce::Component::SafePointer<LaneGrid> safe (this);
    auto finish = [safe, lane] (bool keep)
    {
        if (safe == nullptr || safe->nameEditor == nullptr) return;
        if (keep) safe->ed.proc.setLaneTitle (lane, safe->nameEditor->getText());
        juce::MessageManager::callAsync ([safe] { if (safe != nullptr) { safe->nameEditor.reset(); safe->ed.repaint(); } });
    };
    t->onReturnKey = [finish] { finish (true); };
    t->onFocusLost = [finish] { finish (true); };
    t->onEscapeKey = [finish] { finish (false); };
}

void LaneGrid::itemDropped (const SourceDetails& d)
{
    const int r = rowAt (d.localPosition.y);
    dropRow = -1;
    if (r >= 0)
    {
        const auto path = d.description.toString().fromFirstOccurrenceOf ("adfile:", false, false);
        ed.loadIntoLane (lanes[(size_t) r], juce::File (path));
    }
    repaint();
}

// ── Drag keys ────────────────────────────────────────────────────────────────
void DragKey::mouseDrag (const juce::MouseEvent& e)
{
    juce::TextButton::mouseDrag (e);
    if (dragged || ! e.mouseWasDraggedSinceMouseDown() || makeFiles == nullptr) return;
    if (allowed && ! allowed()) return;
    dragged = true;
    const auto files = makeFiles();
    if (! files.isEmpty()) juce::DragAndDropContainer::performExternalDragDropOfFiles (files, false, this);
}

void DragKey::mouseUp (const juce::MouseEvent& e)
{
    const bool wasDrag = dragged || e.mouseWasDraggedSinceMouseDown();
    dragged = false;
    if (wasDrag)
    {   // a drag (or a press that moved past the threshold) is never a click
        setState (juce::Button::buttonNormal);
        return;
    }
    juce::TextButton::mouseUp (e);
}

// ── Editor ───────────────────────────────────────────────────────────────────
static constexpr int W = 1240, H = 752, padX = 44;   // (Sam, 1 Dec: the empty strip under the sample panel is gone)
static constexpr int mainY = 122, mainH = 438, gridW = 756, finderX = 820;
static constexpr int gridY = 166;

// One tip at a time under the panel, changing every 7 s: the things you'd otherwise never find
static const char* const footTips[] = {
    "Click a step to add a hit. Alt-drag a hit up or down (or right-drag) to change its volume: the fainter, the quieter.",
    "The padlock on a lane locks it: RANDOM, MUTATE, FILLS, presets and SHUFFLE KIT leave it alone.",
    "Double-click a lane name to rename it. The × removes a lane (+ LANE brings it back). The dice gives that lane a new pattern.",
    "Click the style name for presets. The arrow on FILLS picks how often fills come. UNDO and HISTORY step back.",
    "Arrow keys in DRUM FINDER step through sounds; with LIVE on they swap in while the beat plays.",
};
static constexpr int numFootTips = (int) (sizeof (footTips) / sizeof (footTips[0]));

AutoDrumsAudioProcessorEditor::AutoDrumsAudioProcessorEditor (AutoDrumsAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p), finder (p), grid (*this), proPanel (p), presetPanel (*this)
{
    laf.reset (new HardwareLookAndFeel());
    setLookAndFeel (laf.get());
    proc.library->start();   // DRUM FINDER reads your folders only once you open the plugin window
    auto& apvts = proc.getApvts();

    runAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, "generator", runButton);
    runButton.setClickingTogglesState (true);
    runButton.setTooltip ("Play the pattern with the host (off = silent)");
    for (auto* b : { &runButton, &prevStyle, &nextStyle, &fillsButton, &presetsButton, &randomButton, &mutateButton, &undoButton,
                     &redoButton, &historyButton, &soundsButton, &addLaneButton, &loadButton })
        addAndMakeVisible (b);
    addAndMakeVisible (styleScreen);
    addAndMakeVisible (bpmScreen);
    bpmScreen.setTooltip ("Your track's tempo: AutoDrums always plays in time with it");
    auto stepStyle = [this] (int dir)
    {
        const bool u = proc.unlocked.load();
        int st = proc.currentStyleIndex();
        for (int k = 0; k < styles::numStyles(); ++k)
        {
            st = (st + dir + styles::numStyles()) % styles::numStyles();
            if (ad::gate::style (st, u)) { proc.setStyleIndex (st); laneChanged(); return; }
        }
    };
    prevStyle.onClick = [stepStyle] { stepStyle (-1); };
    nextStyle.onClick = [stepStyle] { stepStyle (1); };
    prevStyle.setTooltip ("Previous style"); nextStyle.setTooltip ("Next style");
    styleScreen.setTooltip ("Click for presets: every style and your own. < > step through the styles");
    styleScreen.onClick = [this] { openPresets(); };   // the presets (Sam, 1 Dec: no separate PRESETS button)
    fillsButton.setTooltip ("FILLS: click = add a fill, or a new one if there is one (your pattern stays). The arrow: every 4 bars, every 8, AUTO or off.");
    fillsButton.onClick = [this]
    {
        auto* prm = proc.getApvts().getParameter ("fills");
        const int old = (int) std::lround (proc.getApvts().getRawParameterValue ("fills")->load());
        auto setMode = [this, prm, old] (int f, bool newFill)
        {
            if (f != old) { prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 ((float) f)); prm->endChangeGesture(); }
            proc.applyFills (old, newFill);
            laneChanged();
        };
        if (juce::ModifierKeys::currentModifiers.isPopupMenu() || fillsButton.getMouseXYRelative().x > fillsButton.getWidth() - 28)
        {
            juce::PopupMenu m;
            for (int f = 0; f < styles::numFillModes; ++f) m.addItem (100 + f, f == styles::fillsOff ? juce::String ("No fills") : juce::String (styles::fillsName (f)), true, f == old);
            juce::Component::SafePointer<AutoDrumsAudioProcessorEditor> safe (this);
            m.setLookAndFeel (&getLookAndFeel());
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&fillsButton), [safe, setMode] (int r)
            {
                if (safe != nullptr && r >= 100) setMode (r - 100, r - 100 != styles::fillsOff);
            });
            return;
        }
        setMode (old == styles::fillsOff ? (int) styles::fillsAuto : old, true);   // add a fill / a new fill
        laneChanged();
    };
    presetsButton.setTooltip ("Starting points for every style. The dice vary them.");
    presetsButton.onClick = [this] { openPresets(); };
    for (int i = 0; i < 4; ++i)
    {
        addAndMakeVisible (barButtons[(size_t) i]);
        barButtons[(size_t) i].onClick = [this, i]
        {
            auto* prm = proc.getApvts().getParameter ("bars");
            const int oldBars = proc.currentBars();
            prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 ((float) i)); prm->endChangeGesture();
            proc.resizePattern (oldBars);   // keeps your pattern (Sam, 1 Dec: switching 1 -> 2 bars re-rolled everything)
            refreshLanes();
            laneChanged();
        };
    }
    randomButton.setTooltip ("A new roll of this style. Locked lanes (the dot by a lane name) and the sounds stay.");
    randomButton.onClick = [this] { proc.randomizeMovementPattern(); laneChanged(); };
    mutateButton.setTooltip ("A few small changes to the pattern you have (never the anchors or locked lanes)");
    mutateButton.onClick = [this] { proc.mutatePattern(); laneChanged(); };
    undoButton.setTooltip ("Back to the pattern before");
    undoButton.onClick = [this] { if (proc.undo()) laneChanged(); };
    redoButton.setTooltip ("Forward again");
    redoButton.onClick = [this] { if (proc.redo()) laneChanged(); };
    historyButton.setTooltip ("Your last 20 patterns and the ones you kept");
    historyButton.onClick = [this] { openHistoryMenu(); };
    soundsButton.setTooltip ("New sounds for every unlocked lane from DRUM FINDER (the pattern stays)");
    soundsButton.onClick = [this]
    {
        if (! ad::gate::randomSounds (proc.unlocked.load())) { openPro ("RANDOM SOUNDS IS AN UPGRADE FEATURE"); return; }
        juce::Random rng;
        proc.randomSounds (rng, finder.scope());
        laneChanged();
    };
    viewButton.setTooltip ("The pattern full size (for videos). Press again to go back.");
    viewButton.onClick = [this] { setBigView (! bigView); };
    addAndMakeVisible (viewButton);
    addLaneButton.setTooltip ("Add a lane, bring back one you removed, or RESET LANES to get all the standard lanes back");
    addAndMakeVisible (clearButton);
    clearButton.setTooltip ("Clear every hit (locked lanes stay). UNDO brings them back");
    clearButton.onClick = [this] { proc.clearPattern(); laneChanged(); };
    addLaneButton.onClick = [this]
    {
        auto addNew = [this]
        {
            for (int i = 0; i < 4; ++i)
            {
                const auto l = (DrumLane) ((int) DrumLane::extra1 + i);
                if (! extraShown.test ((size_t) i) && ! proc.getEngine().laneHasActiveSteps (l)) { extraShown.set ((size_t) i); break; }
            }
            refreshLanes();
        };
        juce::PopupMenu m;   // same look as HISTORY: header, capitals
        m.addSectionHeader ("LANES");
        int extras = 0;
        for (int i = 0; i < 4; ++i) if (extraShown.test ((size_t) i)) ++extras;
        m.addItem (1000, "NEW LANE", extras < 4);
        bool anyHidden = false;
        for (auto l : AutoDrumsAudioProcessor::displayLanes())
            if (proc.isLaneHidden ((int) l)) { anyHidden = true; m.addItem (1 + (int) l, "BRING BACK " + proc.laneTitle (l).toUpperCase()); }
        m.addSeparator();
        m.addItem (2000, "RESET LANES (all the standard lanes back)", anyHidden);
        juce::Component::SafePointer<AutoDrumsAudioProcessorEditor> safe (this);
        m.setLookAndFeel (&getLookAndFeel());
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addLaneButton), [safe, addNew] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            if (r == 1000) { addNew(); return; }
            if (r == 2000) { safe->resetLanes(); return; }
            safe->proc.setLaneHidden (r - 1, false);
            safe->refreshLanes();
        });
    };
    loadButton.setTooltip ("Load a WAV / AIFF into this lane (or drop one on the lane)");
    loadButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Load " + AutoDrumsAudioProcessor::laneName (selectedLane) + " sample",
                                                       juce::File::getSpecialLocation (juce::File::userDesktopDirectory), "*.wav;*.aif;*.aiff;*.flac");
        juce::Component::SafePointer<AutoDrumsAudioProcessorEditor> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe] (const juce::FileChooser& fc) { if (safe != nullptr && fc.getResult().existsAsFile()) safe->loadIntoLane (safe->selectedLane, fc.getResult()); });
    };

    for (auto* s : { &amountKnob, &densityKnob, &variationKnob, &outputKnob, &swingKnob, &pitchKnob, &levelKnob, &attackKnob, &lengthKnob })
    {
        configureKnob (*s);
        addAndMakeVisible (s);
    }
    amountAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, "amount", amountKnob);
    amountKnob.setTooltip ("How wild RANDOM and MUTATE get: subtle to wild");
    densityKnob.setTooltip ("How many hits: only the anchors at 0, everything the style allows at 100");
    variationKnob.setTooltip ("How different each bar is from the others");
    densityAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, "density", densityKnob);
    variationAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, "variation", variationKnob);
    outputAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, "output", outputKnob);
    outputKnob.setTextValueSuffix (" dB");
    swingKnob.setRange (0.0, DrumEngine::maxSwing, 0.01);
    pitchKnob.setRange (-24.0, 24.0, 1.0);  pitchKnob.setTextValueSuffix (" st");
    levelKnob.setRange (-24.0, 12.0, 0.1);  levelKnob.setTextValueSuffix (" dB");
    attackKnob.setRange (-100.0, 100.0, 1.0); attackKnob.setTextValueSuffix (" %");
    lengthKnob.setRange (5.0, 100.0, 1.0);  lengthKnob.setTextValueSuffix (" %");
    swingKnob.onValueChange  = [this] { proc.setLaneSwing (selectedLane, (float) swingKnob.getValue()); };
    pitchKnob.onValueChange  = [this] { proc.setLanePitch (selectedLane, (float) pitchKnob.getValue()); repaint (waveArea); };
    levelKnob.onValueChange  = [this] { proc.setLaneLevel (selectedLane, (float) levelKnob.getValue()); repaint (waveArea); };
    attackKnob.onValueChange = [this] { proc.setLaneAttack (selectedLane, (float) attackKnob.getValue()); repaint (waveArea); };
    lengthKnob.onValueChange = [this] { proc.setLaneDecay (selectedLane, (float) lengthKnob.getValue()); proc.setLaneRelease (selectedLane, 12.0f); repaint (waveArea); };

    auto desktop = [this] (const juce::String& what, const juce::String& ext) { return stampFile (what, ext); };
    midiKey.setTooltip ("Click: MIDI IN (lit = AutoDrums plays the MIDI notes on its track instead of the pattern). Drag: the pattern into your DAW as MIDI");
    midiKey.makeFiles = [this, desktop] { auto f = desktop ("Pattern", ".mid"); return proc.exportMidiPattern (f) ? juce::StringArray { f.getFullPathName() } : juce::StringArray(); };
    audioKey.setTooltip ("Drag the beat into your DAW as a WAV loop (click: save to the Desktop)");
    audioKey.makeFiles = [this, desktop] { auto f = desktop ("Loop", ".wav"); return proc.exportAudioLoop (f) ? juce::StringArray { f.getFullPathName() } : juce::StringArray(); };
    audioKey.allowed = [this] { if (ad::gate::loopDrag (proc.unlocked.load())) return true; openPro ("AUDIO DRAG-OUT IS AN UPGRADE FEATURE"); return false; };
    stemsKey.setTooltip ("Drag every lane out as its own WAV");
    stemsKey.makeFiles = [this]
    {
        const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("AutoDrums/StemExports")
                           .getChildFile (juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S"));
        return proc.exportAudioStems (dir);
    };
    kitKey.setTooltip ("Drag out the kit: every lane's one-shot, named, plus the loop");
    kitKey.makeFiles = [this]
    {
        const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("AutoDrums/KitExports")
                           .getChildFile ("AutoDrums Kit " + juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S"));
        return proc.exportKit (dir);
    };
    kitKey.allowed = [this] { if (ad::gate::kitDrag (proc.unlocked.load())) return true; openPro ("KIT DRAG-OUT IS AN UPGRADE FEATURE"); return false; };
    midiKey.onClick = [this]
    {
        if (! ad::gate::midiIn (proc.unlocked.load())) { openPro ("MIDI IN IS AN UPGRADE FEATURE"); return; }   // (dragging MIDI out stays free)
        proc.setMidiInMode (! proc.getMidiInMode());
        syncMidiInKey();
        grid.flash (proc.getMidiInMode() ? "MIDI IN: PLAYING THE MIDI ON THIS TRACK" : "MIDI IN OFF: PLAYING THE PATTERN");
    };
    audioKey.onClick = [this] { if (audioKey.allowed()) audioKey.makeFiles(); };
    stemsKey.onClick = [this]
    {
        proc.exportAudioStems (juce::File::getSpecialLocation (juce::File::userDesktopDirectory)
                                 .getChildFile ("AutoDrums Stems " + juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S")));
    };
    kitKey.onClick = [this]
    {
        if (! kitKey.allowed()) return;
        proc.exportKit (juce::File::getSpecialLocation (juce::File::userDesktopDirectory)
                          .getChildFile ("AutoDrums Kit " + juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S")));
    };
    for (auto* k : { &midiKey, &audioKey, &stemsKey, &kitKey }) addAndMakeVisible (k);
    for (int l = 0; l < DrumEngine::laneCount; ++l) seenLiveHits[(size_t) l] = proc.liveHitCount (l);
    syncMidiInKey();

    addAndMakeVisible (grid);
    addAndMakeVisible (gridScroll);
    addAndMakeVisible (finderButton);
    finder.showTitle = false;   // (the title is on this button)
    finderButton.onClick = [this] { setFinderHidden (! proc.finderHidden); };
    finderButton.setToggleState (! proc.finderHidden, juce::dontSendNotification);
    finderButton.setTooltip ("Open / close DRUM FINDER (closed: the grid gets the room)");
    grid.onScroll = [this] (float d)
    {
        const double range = gridScroll.getMaximumRangeLimit() - gridScroll.getCurrentRangeSize();
        gridScroll.setCurrentRangeStart (juce::jlimit (0.0, juce::jmax (0.0, range), gridScroll.getCurrentRangeStart() - d * 600.0));
    };
    gridScroll.setAutoHide (true);
    gridScroll.setColour (juce::ScrollBar::thumbColourId, Pal::lampOff);

    addAndMakeVisible (finder);
    finder.onLocked = [this] (const juce::String& why) { openPro (why); };
    finder.onSampleLoaded = [this] { laneChanged(); };

    licenceButton.getProperties().set ("pill", true);
    licenceButton.onClick = [this] { openPro ({}); };
    addAndMakeVisible (licenceButton);
    proPanel.onLicenceChanged = [this] { updateLocks(); finder.refresh(); repaint(); };
    addChildComponent (proPanel);
    addChildComponent (presetPanel);

    setSize (W, H);
    refreshLanes();
    selectLane (DrumLane::kick);
    updateLocks();
    startTimerHz (30);
}

AutoDrumsAudioProcessorEditor::~AutoDrumsAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void AutoDrumsAudioProcessorEditor::configureKnob (juce::Slider& s)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 16);
    s.setColour (juce::Slider::textBoxTextColourId, Pal::silkMid);
    s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    s.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
}

juce::File AutoDrumsAudioProcessorEditor::stampFile (const juce::String& what, const juce::String& ext) const
{
    const auto now = juce::Time::getCurrentTime();
    return juce::File::getSpecialLocation (juce::File::userDesktopDirectory)
             .getChildFile ("AutoDrums " + proc.getSoloLabel() + " " + what + " " + now.formatted ("%Y%m%d-%H%M%S") + "-"
                            + juce::String (now.toMilliseconds() % 1000) + ext);
}

void AutoDrumsAudioProcessorEditor::refreshLanes()
{
    grid.lanes.clear();
    for (auto l : AutoDrumsAudioProcessor::displayLanes())
    {
        const bool extra = l == DrumLane::extra1 || l == DrumLane::extra2 || l == DrumLane::extra3 || l == DrumLane::extra4;
        const int extraIndex = (int) l - (int) DrumLane::extra1;
        const bool shown = extra ? extraShown.test ((size_t) extraIndex) : ! proc.isLaneHidden ((int) l);
        if (shown || proc.getEngine().laneHasActiveSteps (l)) grid.lanes.push_back (l);
    }
    grid.bars = proc.currentBars();
    layoutGrid();
    const int gw = grid.getWidth();
    const float avail = (float) (gw - LaneGrid::nameW - 4);
    grid.cellW = juce::jmax (17.0f, avail / (float) DrumEngine::stepsPerBar);   // always the 1-bar zoom; more bars scroll (Sam, 30 Nov)
    // the lanes fill the grid area; more lanes = shorter rows (Sam, 30 Nov)
    grid.rowH = juce::jlimit (22, bigView ? 52 : 44, (grid.getHeight() - LaneGrid::headerH - 4) / juce::jmax (1, (int) grid.lanes.size()));
    const int contentW = grid.contentWidth();
    gridScroll.setRangeLimits (0.0, (double) juce::jmax (gw, contentW));
    gridScroll.setCurrentRange ((double) grid.scrollX, (double) gw);
    gridScroll.setVisible (contentW > gw);
    if (contentW <= gw) grid.scrollX = 0;
    grid.repaint();
}

int AutoDrumsAudioProcessorEditor::gridWidth() const
{
    return proc.finderHidden ? W - 2 * padX : gridW;   // DRUM FINDER closed: the grid takes the room
}

void AutoDrumsAudioProcessorEditor::setFinderHidden (bool hidden)
{
    proc.finderHidden = hidden;
    finderButton.setToggleState (! hidden, juce::dontSendNotification);
    resized();
    refreshLanes();
    repaint();
}

void AutoDrumsAudioProcessorEditor::resetLanes()
{
    for (auto l : AutoDrumsAudioProcessor::displayLanes()) proc.setLaneHidden ((int) l, false);
    refreshLanes();
}

void AutoDrumsAudioProcessorEditor::removeLane (DrumLane lane)
{
    const int i = (int) lane - (int) DrumLane::extra1;
    proc.clearLane (lane);   // (UNDO brings the hits back)
    if (i >= 0 && i < 4) extraShown.reset ((size_t) i);
    else proc.setLaneHidden ((int) lane, true);   // a built-in lane: hidden until + LANE brings it back
    if (selectedLane == lane) selectLane (DrumLane::kick);
    laneChanged();
}

void AutoDrumsAudioProcessorEditor::layoutGrid()
{
    if (bigView)
    {
        grid.setBounds (padX, gridY, W - 2 * padX, H - gridY - 70);
        gridScroll.setBounds (padX + LaneGrid::nameW, H - 64, W - 2 * padX - LaneGrid::nameW, 8);
    }
    else
    {
        grid.setBounds (padX, gridY, gridWidth(), LaneGrid::headerH + 14 * 25 + 4);
        gridScroll.setBounds (padX + LaneGrid::nameW, gridY + LaneGrid::headerH + 14 * 25 + 8, gridWidth() - LaneGrid::nameW, 8);
    }
    finder.setVisible (! bigView && ! proc.finderHidden);
    finderButton.setVisible (! bigView);
    for (auto* c : std::initializer_list<juce::Component*> { &loadButton, &swingKnob, &pitchKnob, &levelKnob, &attackKnob, &lengthKnob,
                                                             &midiKey, &audioKey, &stemsKey, &kitKey })
        c->setVisible (! bigView);
}

void AutoDrumsAudioProcessorEditor::setBigView (bool on)
{
    bigView = on;
    viewButton.setToggleState (on, juce::dontSendNotification);
    viewButton.setButtonText (on ? "BACK" : "FULL VIEW");
    resized();
    refreshLanes();
    repaint();
}

void AutoDrumsAudioProcessorEditor::selectLane (DrumLane lane)
{
    selectedLane = lane;
    syncLaneControls();
    finder.setLane (lane);
    grid.repaint();
    repaint();
}

void AutoDrumsAudioProcessorEditor::loadIntoLane (DrumLane lane, const juce::File& f)
{
    if (proc.laneLocked (lane)) { openPro ("RIM, SHAKER AND TOM ARE IN THE UPGRADE"); return; }
    if (proc.loadSampleUndoable (lane, f))
    {
        proc.library->addRecent (f.getFullPathName());
        if (! proc.hostPlaying.load()) proc.previewFile (f);
        if (lane != selectedLane) selectLane (lane);
        laneChanged();
        finder.selectPath (f.getFullPathName());
    }
}

void AutoDrumsAudioProcessorEditor::laneChanged()
{
    refreshLanes();
    syncLaneControls();
    grid.repaint();
    repaint();
}

void AutoDrumsAudioProcessorEditor::syncLaneControls()
{
    swingKnob.setValue (proc.getLaneSwing (selectedLane), juce::dontSendNotification);
    pitchKnob.setValue (proc.getLanePitch (selectedLane), juce::dontSendNotification);
    levelKnob.setValue (proc.getLaneLevel (selectedLane), juce::dontSendNotification);
    attackKnob.setValue (proc.getLaneAttack (selectedLane), juce::dontSendNotification);
    lengthKnob.setValue (proc.getLaneDecay (selectedLane), juce::dontSendNotification);
}

void AutoDrumsAudioProcessorEditor::updateLocks()
{
    const bool u = proc.unlocked.load();
    auto lock = [] (juce::Button& b, bool l) { if ((bool) b.getProperties().getWithDefault ("locked", false) != l) { b.getProperties().set ("locked", l); b.repaint(); } };
    lock (kitKey, ! ad::gate::kitDrag (u));
    lock (midiKey, ! ad::gate::midiIn (u));   // the padlock is for MIDI IN (click); the drag-out still works
    lock (audioKey, ! ad::gate::loopDrag (u));
    const auto& li = proc.licenceInfo;
    const auto t = li.buttonText();
    const bool warnCol = li.kind == hz::LicenceInfo::trialExpired || li.kind == hz::LicenceInfo::needsActivation;
    if (licenceButton.getButtonText() != t || (bool) licenceButton.getProperties()["warn"] != warnCol || licenceButton.getWidth() == 0)
    {
        licenceButton.setButtonText (t);
        licenceButton.getProperties().set ("warn", warnCol);
        const int w = (int) std::ceil (textWidth (Fonts::led (11.5f, 0.1f), t)) + 24;
        licenceButton.setBounds (padX, 88, w, 20);
        licenceButton.repaint();
    }
    const int style = proc.currentStyleIndex();
    const auto& sd = styles::get (style);
    const auto fills = (int) std::lround (proc.getApvts().getRawParameterValue ("fills")->load());
    const double bpm = proc.getLastBpm();   // your track's tempo (AutoDrums always plays at it)
    const juce::String trackBpm = std::abs (bpm - std::round (bpm)) < 0.05 ? juce::String (juce::roundToInt (bpm)) : juce::String (bpm, 1);
    if (bpmScreen.name != trackBpm) { bpmScreen.name = trackBpm; bpmScreen.sub = "BPM"; bpmScreen.repaint(); }
    const juce::String bpmText = juce::String (sd.bpm) + " BPM";   // the style's home tempo (Sam, 1 Dec: back under the name)
    // your own pattern / preset: its name big, the style it came from small (Sam, 1 Dec)
    const bool own = proc.patternName.isNotEmpty();
    bool blank = ! own;   // nothing in the grid and no name: say so (Sam, 1 Dec: "HOUSE" read as a preset that had loaded)
    if (blank)
    {
        const juce::ScopedLock l (proc.getEngineLock());
        for (int ln = 0; ln < DrumEngine::laneCount && blank; ++ln) blank = ! proc.getEngine().laneHasActiveSteps ((DrumLane) ln);
    }
    const juce::String bigName = blank ? juce::String ("NO PRESET") : own ? proc.patternName.toUpperCase() : sd.name.toUpperCase();
    const juce::String sub = blank ? juce::String ("CLICK FOR PRESETS")
                           : own ? sd.name.toUpperCase() + "   " + bpmText : bpmText + "   " + juce::String (sd.swingPct, 0) + "% SWING";
    if (styleScreen.name != bigName || styleScreen.locked != ! ad::gate::style (style, u) || styleScreen.sub != sub)
    {
        styleScreen.name = bigName; styleScreen.sub = sub; styleScreen.locked = ! ad::gate::style (style, u);
        styleScreen.repaint();
    }
    if (const auto ft = "FILLS " + juce::String (styles::fillsName (fills)); fillsButton.getButtonText() != ft) fillsButton.setButtonText (ft);
    undoButton.setEnabled (proc.canUndo());
    redoButton.setEnabled (proc.canRedo());
    lock (soundsButton, ! ad::gate::randomSounds (u));
    const int bars = (int) std::lround (proc.getApvts().getRawParameterValue ("bars")->load());
    for (int i = 0; i < 4; ++i) barButtons[(size_t) i].setToggleState (i == bars, juce::dontSendNotification);
}

void AutoDrumsAudioProcessorEditor::syncMidiInKey()
{
    const bool on = proc.midiInActive();
    midiKey.setToggleState (on, juce::dontSendNotification);
    midiKey.setButtonText (on ? "MIDI IN" : "MIDI");
    if (grid.midiIn != on)
    {
        grid.midiIn = on;
        grid.repaint();
    }
}

void AutoDrumsAudioProcessorEditor::timerCallback()
{
    syncMidiInKey();   // (the mode also comes back with a loaded song)
    if (grid.midiIn)
    {   // the hits coming in: each lane's cell lights for ~150 ms on the step it landed on
        const auto now = juce::Time::getMillisecondCounter();
        bool any = false;
        for (int l = 0; l < DrumEngine::laneCount; ++l)
        {
            const auto c = proc.liveHitCount (l);
            if (c != seenLiveHits[(size_t) l])
            {
                seenLiveHits[(size_t) l] = c;
                grid.liveStep[(size_t) l] = proc.liveHitStep (l);
                grid.liveVel[(size_t) l] = proc.liveHitVelocity (l);
                grid.liveUntil[(size_t) l] = now + 150;
                any = true;
            }
            else if (grid.liveUntil[(size_t) l] != 0 && now >= grid.liveUntil[(size_t) l])
            {
                grid.liveUntil[(size_t) l] = 0;
                any = true;
            }
        }
        if (any) grid.repaint();
    }
    if (const int t = (int) ((juce::Time::getMillisecondCounter() / 7000u) % (juce::uint32) numFootTips); t != footTip)
    {
        footTip = t;
        repaint (0, H - 44, W, 30);
    }
    if (const int v = proc.licenceVersion.load(); v != seenLicenceVersion)
    {
        seenLicenceVersion = v;
        proPanel.licenceChanged();
        finder.refresh();
        grid.repaint();
        repaint();
    }
    updateLocks();
    if (proc.currentBars() != grid.bars) refreshLanes();
    if (const auto st = finder.statusText(); st != lastFinderStatus)
    {
        lastFinderStatus = st;
        repaint (finderX + 150, 122, W - padX - finderX - 150, 38);
    }
    const int step = proc.hostPlaying.load() ? proc.currentStep() : -1;
    if (step != grid.playStep)
    {
        grid.playStep = step;
        // keep the playing bar in view when the pattern is wider than the grid
        if (step >= 0 && grid.contentWidth() > grid.getWidth())
        {
            const float x = step * grid.cellW;
            if (x < grid.scrollX || x > grid.scrollX + (grid.getWidth() - LaneGrid::nameW - grid.cellW))
            {
                const int bar = step / DrumEngine::stepsPerBar;
                grid.scrollX = juce::jlimit (0, grid.contentWidth() - grid.getWidth(), (int) (bar * DrumEngine::stepsPerBar * grid.cellW));
                gridScroll.setCurrentRangeStart (grid.scrollX);
            }
        }
        grid.repaint();
    }
    if ((int) gridScroll.getCurrentRangeStart() != grid.scrollX) { grid.scrollX = (int) gridScroll.getCurrentRangeStart(); grid.repaint(); }
}

void AutoDrumsAudioProcessorEditor::resized()
{
    auto keys = juce::Rectangle<int> (262, 40, 640, 50);
    runButton.setBounds (keys.removeFromLeft (58)); keys.removeFromLeft (10);
    prevStyle.setBounds (keys.removeFromLeft (30)); keys.removeFromLeft (3);
    styleScreen.setBounds (keys.removeFromLeft (172).reduced (0, 2)); keys.removeFromLeft (3);
    nextStyle.setBounds (keys.removeFromLeft (30)); keys.removeFromLeft (8);
    bpmScreen.setBounds (keys.removeFromLeft (60).reduced (0, 2)); keys.removeFromLeft (12);
    for (auto& b : barButtons) { b.setBounds (keys.removeFromLeft (34)); keys.removeFromLeft (2); }
    keys.removeFromLeft (8);
    // RANDOM and MUTATE sit up here with the knobs that shape them (Sam, 1 Dec); presets open from the style screen
    randomButton.setBounds (keys.removeFromLeft (96));
    presetsButton.setVisible (false);
    amountKnob.setBounds (920, 38, 66, 70);
    densityKnob.setBounds (990, 38, 66, 70);
    variationKnob.setBounds (1060, 38, 66, 70);
    outputKnob.setBounds (1130, 38, 66, 70);

    // DRUM FINDER's button: above the finder when it's open, at the right end of the toolbar when it's closed
    const auto finderButtonArea = juce::Rectangle<int> (proc.finderHidden ? W - padX - 150 : finderX, 122, 150, 38);
    finderButton.setBounds (finderButtonArea);
    auto strip = juce::Rectangle<int> (padX, 122, proc.finderHidden ? finderButtonArea.getX() - 12 - padX : gridW, 38);
    // MUTATE UNDO REDO HISTORY CLEAR | FILLS RANDOM SOUNDS + LANE ... FULL VIEW (Sam, 1 Dec)
    mutateButton.setBounds (strip.removeFromLeft (76)); strip.removeFromLeft (4);
    undoButton.setBounds (strip.removeFromLeft (54)); strip.removeFromLeft (3);
    redoButton.setBounds (strip.removeFromLeft (54)); strip.removeFromLeft (4);
    historyButton.setBounds (strip.removeFromLeft (74)); strip.removeFromLeft (4);
    clearButton.setBounds (strip.removeFromLeft (60)); strip.removeFromLeft (10);
    fillsButton.setBounds (strip.removeFromLeft (122)); strip.removeFromLeft (4);
    soundsButton.setBounds (strip.removeFromLeft (118)); strip.removeFromLeft (4);
    addLaneButton.setBounds (strip.removeFromLeft (62));
    strip.removeFromRight (2);
    viewButton.setBounds (bigView ? juce::Rectangle<int> (W - padX - 110, 122, 110, 38) : strip.removeFromRight (88));
    for (auto* b : { &historyButton, &soundsButton, &addLaneButton, &clearButton }) b->setVisible (! bigView);
    layoutGrid();
    finder.setBounds (finderX, gridY, W - padX - finderX, mainY + mainH - gridY);

    infoArea = { padX, 584, 220, 64 };
    loadButton.setBounds (padX, 664, 130, 44);
    waveArea = { 282, 590, 320, 112 };
    const int kx = 622, ky = 600;
    swingKnob.setBounds (kx, ky, 64, 80);
    pitchKnob.setBounds (kx + 68, ky, 64, 80);
    levelKnob.setBounds (kx + 136, ky, 64, 80);
    attackKnob.setBounds (kx + 204, ky, 64, 80);
    lengthKnob.setBounds (kx + 272, ky, 64, 80);
    midiKey.setBounds (982, 590, 104, 50);
    audioKey.setBounds (1092, 590, 104, 50);
    stemsKey.setBounds (982, 648, 104, 50);
    kitKey.setBounds (1092, 648, 104, 50);
    proPanel.setBounds (getLocalBounds());
    presetPanel.setBounds (getLocalBounds());
    renderBackground();
    updateLocks();
}

void AutoDrumsAudioProcessorEditor::renderBackground()
{
    // 2.1.1: drawn on the CPU (SoftwareImageType) at the screen's real pixel scale, so it's copied 1:1. On Windows the
    // default image type is a Direct2D GPU bitmap, and a customer (Ableton 12, Win 11) got coloured vertical lines
    // baked into the background from it
    const float sc = bgScale > 0.5f ? bgScale : 2.0f;
    background = juce::Image (juce::Image::ARGB, (int) std::ceil (W * sc), (int) std::ceil (H * sc), true, juce::SoftwareImageType());
    juce::Graphics g (background);
    g.addTransform (juce::AffineTransform::scale (sc));
    g.setColour (juce::Colour (0xff0a0a0b)); g.fillAll();
    g.setGradientFill (juce::ColourGradient (Pal::panelTop, 0, 0, Pal::panelBot, 0, (float) H, false));
    g.fillRoundedRectangle (juce::Rectangle<float> (0, 0, (float) W, (float) H), 10.0f);
    g.setColour (juce::Colours::white.withAlpha (0.022f));
    for (int x = 0; x < W; x += 3) g.fillRect ((float) x, 0.0f, 1.0f, (float) H);
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.drawLine (10.0f, 0.5f, W - 10.0f, 0.5f, 1.0f);
    drawScrew (g, { 19.0f, 19.0f }, 0.49f);
    drawScrew (g, { W - 19.0f, 19.0f }, -0.91f);
    drawScrew (g, { 19.0f, H - 19.0f }, 1.29f);
    drawScrew (g, { W - 19.0f, H - 19.0f }, -0.21f);

    g.setFont (Fonts::silkSemi (12.0f, 0.34f));
    g.setColour (juce::Colour (0xffa9adb3));
    g.drawText ("99HERTZ", padX, 34, 240, 16, juce::Justification::centredLeft);
    const auto logo = Fonts::silkBold (31.0f, 0.06f);
    g.setFont (logo);
    g.setColour (Pal::silk);
    g.drawText ("AUTO", padX, 50, 240, 36, juce::Justification::centredLeft);
    g.setColour (Pal::accent);
    g.drawText ("DRUMS", padX + (int) textWidth (logo, "AUTO") - 2, 50, 160, 36, juce::Justification::centredLeft);
    g.setFont (Fonts::led (10.5f, 0.08f));
    g.setColour (Pal::silkLo);
    g.drawText ("v" JucePlugin_VersionString, padX + 150, 36, 60, 14, juce::Justification::centredLeft);

    g.setFont (Fonts::silkSemi (11.0f, 0.24f));
    g.setColour (Pal::silkLo);
    auto above = [&] (const juce::String& t, juce::Rectangle<int> r) { g.drawText (t, r.getX() - 10, r.getY() - 17, r.getWidth() + 20, 14, juce::Justification::centred); };
    above ("STYLE", styleScreen.getBounds());
    above ("TRACK", bpmScreen.getBounds());
    above ("BARS", barButtons[0].getBounds().getUnion (barButtons[3].getBounds()));
    auto below = [&] (const juce::String& t, const juce::Slider& s) { g.drawText (t, s.getX() - 10, s.getY() - 14, s.getWidth() + 20, 14, juce::Justification::centred); };
    below ("AMOUNT", amountKnob);
    below ("DENSITY", densityKnob);
    below ("VARIATION", variationKnob);
    below ("OUTPUT", outputKnob);
    if (! bigView)
    {
        below ("SWING", swingKnob);
        below ("PITCH", pitchKnob);
        below ("LEVEL", levelKnob);
        below ("ATTACK", attackKnob);
        below ("LENGTH", lengthKnob);
        g.drawText ("DRAG INTO YOUR DAW", 982, 572, 214, 14, juce::Justification::centred);
    }

    g.setColour (juce::Colours::white.withAlpha (0.16f));
    g.fillRect ((float) padX, 112.0f, (float) (W - 2 * padX), 1.0f);
    if (bigView) return;
    g.fillRect ((float) padX, 568.0f, (float) (W - 2 * padX), 1.0f);
    if (! proc.finderHidden) g.fillRect ((float) finderX - 12.0f, 122.0f, 1.0f, (float) mainH - 4.0f);
    drawScreen (g, waveArea.toFloat());
}

void AutoDrumsAudioProcessorEditor::paintOverChildren (juce::Graphics& g)
{
    if (! fillsButton.isVisible()) return;
    // FILLS: a ▾ zone on the right (click it for every 4 / every 8 / AUTO / off), so nobody has to know about right-click
    const auto b = fillsButton.getBounds().toFloat();
    const float x = b.getRight() - 28.0f;
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillRect (x, b.getY() + 8.0f, 1.0f, b.getHeight() - 14.0f);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.fillRect (x + 1.0f, b.getY() + 8.0f, 1.0f, b.getHeight() - 14.0f);
    const float cx = x + 14.0f, cy = b.getCentreY() + 3.0f;
    juce::Path tri;
    tri.addTriangle (cx - 4.5f, cy - 2.5f, cx + 4.5f, cy - 2.5f, cx, cy + 3.0f);
    g.setColour (fillsButton.isMouseOver() ? Pal::silk : Pal::silkMid);
    g.fillPath (tri);
}


void AutoDrumsAudioProcessorEditor::paint (juce::Graphics& g)
{
    const float ps = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (ps > 0.5f && std::abs (ps - bgScale) > 0.01f) { bgScale = ps; renderBackground(); }
    g.drawImage (background, getLocalBounds().toFloat());
    const bool u = proc.unlocked.load();
    if (! bigView && ! proc.finderHidden)
    {   // DRUM FINDER's count / reading progress, next to its button (was baked into the background: froze at "NO FOLDERS YET")
        g.setFont (Fonts::led (11.5f, 0.06f));
        glowText (g, finder.statusText(), juce::Rectangle<float> ((float) finderX + 160.0f, 122.0f, (float) (W - padX - finderX) - 160.0f, 38.0f),
                  juce::Justification::centredRight, Pal::accent);
    }

    if (bigView)
    {
        g.setFont (Fonts::silkMed (12.0f, 0.06f));
        g.setColour (Pal::silkLo);
        g.drawText ("FULL VIEW: click steps to edit, the dice re-roll one lane. BACK returns to DRUM FINDER.", juce::Rectangle<int> (padX, H - 40, W - 2 * padX, 18), juce::Justification::centred);
        return;
    }
    // selected lane
    const auto lane = selectedLane;
    g.setFont (Fonts::silkBold (20.0f, 0.14f));
    g.setColour (Pal::silk);
    g.drawText (proc.laneTitle (lane).toUpperCase(), infoArea.getX(), infoArea.getY(), 220, 24, juce::Justification::centredLeft);
    if (proc.laneLocked (lane))
        padlock (g, { (float) infoArea.getX() + textWidth (Fonts::silkBold (20.0f, 0.14f), proc.laneTitle (lane).toUpperCase()) + 8.0f, (float) infoArea.getY() + 5.0f, 10.0f, 13.0f }, Pal::silkLo);
    g.setFont (Fonts::led (13.0f, 0.02f));
    g.setColour (Pal::accent);
    g.drawFittedText (proc.getLoadedSampleName (lane), juce::Rectangle<int> (infoArea.getX(), infoArea.getY() + 26, 226, 18), juce::Justification::centredLeft, 1, 0.75f);
    {
        juce::String info = "Key " + proc.getLoadedSampleKey (lane).replace ("Key ", "");
        auto snap = proc.library->snapshot();
        const int idx = snap->find (proc.getSamplePath (lane));
        if (idx >= 0)
        {
            const auto& e = snap->entries[(size_t) idx];
            info << "   " << juce::String (df::catLabel (e.cat)).toUpperCase() << (e.source == df::fromBoth ? "  NAME + SOUND" : e.source == df::fromName ? "  BY NAME" : "  BY SOUND");
        }
        g.setFont (Fonts::silkMed (12.0f, 0.04f));
        g.setColour (Pal::silkLo);
        g.drawFittedText (info, juce::Rectangle<int> (infoArea.getX(), infoArea.getY() + 46, 226, 16), juce::Justification::centredLeft, 1, 0.8f);
    }

    // waveform: grey = the raw sample, colour = with this lane's attack / length / level
    {
        auto wr = waveArea.reduced (8, 10);
        const auto raw = proc.getRawWaveformPeaks (lane, wr.getWidth());
        const auto shaped = proc.getWaveformPeaks (lane, wr.getWidth());
        const float mid = (float) wr.getCentreY(), hh = wr.getHeight() * 0.48f;
        for (int x = 0; x < wr.getWidth(); ++x)
        {
            const float a = raw[(size_t) x] * hh, b = shaped[(size_t) x] * hh;
            g.setColour (Pal::silkLo.withAlpha (0.35f));
            g.drawVerticalLine (wr.getX() + x, mid - juce::jmax (0.5f, a), mid + juce::jmax (0.5f, a));
            if (b > 0.3f) { g.setColour (Pal::accent.withAlpha (0.9f)); g.drawVerticalLine (wr.getX() + x, mid - b, mid + b); }
        }
    }

    if (proc.licenceInfo.kind == hz::LicenceInfo::pro && proc.licenceInfo.email.isNotEmpty())
    {
        const auto lb = licenceButton.getBounds();
        g.setFont (Fonts::silkMed (12.0f, 0.04f));
        g.setColour (Pal::silkMid);
        g.drawFittedText (proc.licenceInfo.ownerText(), { lb.getRight() + 8, lb.getY(), 360, lb.getHeight() }, juce::Justification::centredLeft, 1, 0.8f);
    }
    g.setFont (Fonts::silkMed (12.0f, 0.06f));
    g.setColour (Pal::silkLo);
    const juce::String foot = u ? juce::String::fromUTF8 (footTips[juce::jlimit (0, numFootTips - 1, footTip)])
                                : "Free: 4 styles, RANDOM / MUTATE / HISTORY, every 1.0 lane and your own samples. The upgrade adds DRUM FINDER, 6 more styles, all presets, RIM / SHAKER / TOM, KIT drag-out and MIDI IN.";
    g.drawFittedText (foot, juce::Rectangle<int> (padX, H - 40, W - 2 * padX, 18), juce::Justification::centred, 1, 0.8f);
}

bool AutoDrumsAudioProcessorEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
    {
        const auto ext = juce::File (f).getFileExtension().toLowerCase();
        if (ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac" || ext == ".autodrums" || ext == ".xml") return true;
    }
    return false;
}

void AutoDrumsAudioProcessorEditor::filesDropped (const juce::StringArray& files, int x, int y)
{
    for (auto& path : files)
    {
        const juce::File f (path);
        const auto ext = f.getFileExtension().toLowerCase();
        if (ext == ".autodrums" || ext == ".xml")
        {
            if (proc.importTemplatePackage (f)) laneChanged();
            return;
        }
        DrumLane target = selectedLane;
        const auto local = juce::Point<int> (x, y) - grid.getPosition();
        if (grid.getLocalBounds().contains (local))
            if (const int r = grid.rowAt (local.y); r >= 0) target = grid.lanes[(size_t) r];
        loadIntoLane (target, f);
        return;
    }
}

void AutoDrumsAudioProcessorEditor::openLibraryMenu()
{
    juce::Array<juce::File> presets;
    for (auto dir : { juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("99Hertz/AutoDrums/Library"),
                      df::DrumLibrary::dataDir().getChildFile ("Library") })
        for (auto& f : dir.findChildFiles (juce::File::findFiles, true, "*.autodrums")) presets.add (f);
    juce::PopupMenu m;
    m.addItem (1, "Factory house kit (reset pattern)");
    m.addItem (2, "Import .autodrums...");
   #if JucePlugin_Build_Standalone
    m.addItem (3, "Save as .autodrums...");
   #endif
    if (! presets.isEmpty()) m.addSeparator();
    for (int i = 0; i < presets.size(); ++i) m.addItem (100 + i, presets[i].getFileNameWithoutExtension());
    juce::Component::SafePointer<AutoDrumsAudioProcessorEditor> safe (this);
    m.setLookAndFeel (&getLookAndFeel());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetsButton), [safe, presets] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& self = *safe;
        if (r == 1) { self.proc.applyCurrentStylePattern(); self.laneChanged(); }
        else if (r == 2)
        {
            self.chooser = std::make_unique<juce::FileChooser> ("Import AutoDrums template", juce::File::getSpecialLocation (juce::File::userDesktopDirectory), "*.autodrums;*.xml");
            self.chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& fc)
            {
                if (safe != nullptr && fc.getResult().existsAsFile() && safe->proc.importTemplatePackage (fc.getResult())) safe->laneChanged();
            });
        }
        else if (r == 3)
        {
            auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("99Hertz/AutoDrums/Library");
            dir.createDirectory();
            self.chooser = std::make_unique<juce::FileChooser> ("Save AutoDrums template", dir.getChildFile ("AutoDrums Template.autodrums"), "*.autodrums");
            self.chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& fc)
            {
                if (safe != nullptr && fc.getResult() != juce::File()) safe->proc.exportTemplatePackage (fc.getResult().withFileExtension (".autodrums"));
            });
        }
        else if (r >= 100 && self.proc.importTemplatePackage (presets[r - 100])) self.laneChanged();
    });
}

void AutoDrumsAudioProcessorEditor::openStyleMenu()
{
    juce::PopupMenu m;
    const bool u = proc.unlocked.load();
    for (int i = 0; i < styles::numStyles(); ++i)
    {
        const auto& d = styles::get (i);
        const bool ok = ad::gate::style (i, u);
        m.addItem (i + 1, d.name + (ok ? juce::String() : juce::String ("   (upgrade)")), true, i == proc.currentStyleIndex());
    }
    juce::Component::SafePointer<AutoDrumsAudioProcessorEditor> safe (this);
    m.setLookAndFeel (&getLookAndFeel());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&styleScreen), [safe] (int r)
    {
        if (safe == nullptr || r == 0) return;
        if (! safe->proc.setStyleIndex (r - 1)) { safe->openPro ("THIS STYLE IS IN THE UPGRADE"); return; }
        safe->laneChanged();
    });
}

void AutoDrumsAudioProcessorEditor::openHistoryMenu()
{
    juce::PopupMenu m, kept;
    const auto& h = proc.getHistory();
    m.addSectionHeader ("LAST PATTERNS (newest first)");
    for (int i = (int) h.size() - 1; i >= 0; --i)
        m.addItem (1 + i, juce::String ((int) h.size() - i) + ".  " + h[(size_t) i].label.toUpperCase(), true, i == proc.getHistoryPos());
    if (h.empty()) m.addItem (-1, "Nothing yet: press RANDOM", false);
    const auto favs = proc.loadFavourites();
    for (int i = (int) favs.size() - 1; i >= 0; --i) kept.addItem (1000 + i, favs[(size_t) i].label.toUpperCase());
    m.addSeparator();
    m.addSubMenu ("KEPT (" + juce::String ((int) favs.size()) + ")", kept, ! favs.empty());
    juce::Component::SafePointer<AutoDrumsAudioProcessorEditor> safe (this);
    m.setLookAndFeel (&getLookAndFeel());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&historyButton), [safe, favs] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        if (r >= 1000) { safe->proc.pushHistory ("Start"); safe->proc.restorePattern (favs[(size_t) (r - 1000)]); safe->proc.pushHistory ("KEPT " + favs[(size_t) (r - 1000)].label); }
        else safe->proc.restoreHistory (r - 1);
        safe->laneChanged();
    });
}

// ── Style screen ─────────────────────────────────────────────────────────────
void StyleScreen::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    drawScreen (g, r);
    g.setFont (Fonts::led (14.0f, 0.06f));
    glowText (g, name, r.withTrimmedBottom (r.getHeight() * 0.42f).withTrimmedTop (3.0f), juce::Justification::centred, locked ? Pal::warn : Pal::accent);
    g.setFont (Fonts::silkMed (11.0f, 0.06f));
    g.setColour (Pal::silkLo);
    g.drawText (locked ? juce::String ("UPGRADE TO EDIT") : sub, r.withTrimmedTop (r.getHeight() * 0.56f), juce::Justification::centred);
}

// ── Presets ──────────────────────────────────────────────────────────────────
PresetPanel::PresetPanel (AutoDrumsAudioProcessorEditor& e) : ed (e)
{
    nameBox.setTextToShowWhenEmpty ("Name your preset", Pal::silkLo);
    nameBox.setColour (juce::TextEditor::backgroundColourId, Pal::screen);
    nameBox.setColour (juce::TextEditor::textColourId, Pal::accent);
    nameBox.setColour (juce::TextEditor::outlineColourId, Pal::lampOff);
    nameBox.setFont (Fonts::led (14.0f, 0.02f));
    nameBox.setIndents (8, 8);
    for (auto* c : std::initializer_list<juce::Component*> { &nameBox, &saveButton, &importButton, &closeButton }) addAndMakeVisible (c);
    closeButton.onClick = [this] { setVisible (false); };
    saveButton.onClick = [this]
    {
        if (! ad::gate::userPresets (ed.proc.unlocked.load())) { setVisible (false); ed.openPro ("YOUR OWN PRESETS ARE IN THE UPGRADE"); return; }
        auto n = nameBox.getText().trim();
        if (n.isEmpty()) n = styles::get (ed.proc.currentStyleIndex()).name + " " + juce::Time::getCurrentTime().formatted ("%d %b %H%M");
        if (ed.proc.saveUserPreset (n)) { nameBox.clear(); style = -1; repaint(); }
    };
    importButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Import an AutoDrums preset", juce::File::getSpecialLocation (juce::File::userDesktopDirectory), "*.autodrums;*.xml");
        juce::Component::SafePointer<PresetPanel> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& fc)
        {
            if (safe != nullptr && fc.getResult().existsAsFile() && safe->ed.proc.importTemplatePackage (fc.getResult())) { safe->ed.laneChanged(); safe->setVisible (false); }
        });
    };
}

juce::Rectangle<int> PresetPanel::card() const { return getLocalBounds().withSizeKeepingCentre (760, 620); }
juce::Rectangle<int> PresetPanel::styleRow (int i) const { auto c = card(); return { c.getX() + 24, c.getY() + 70 + i * 27, 210, 24 }; }   // 17 rows end above IMPORT
juce::Rectangle<int> PresetPanel::itemRow (int i) const { auto c = card(); return { c.getX() + 252, c.getY() + 74 + i * 44, c.getWidth() - 276, 40 }; }

std::vector<int> PresetPanel::items() const
{
    std::vector<int> v;
    if (style < 0) { for (int i = 0; i < juce::jmin (8, ed.proc.userPresets().size()); ++i) v.push_back (i); return v; }
    for (int i = 0; i < styles::numPresets(); ++i) if (styles::preset (i).style == style) v.push_back (i);
    return v;
}

void PresetPanel::show()
{
    style = ed.proc.currentStyleIndex();
    setVisible (true);
    toFront (true);
    repaint();
}

void PresetPanel::resized()
{
    auto c = card();
    nameBox.setBounds (c.getX() + 252, c.getBottom() - 64, 240, 40);
    saveButton.setBounds (c.getX() + 500, c.getBottom() - 68, 150, 48);
    importButton.setBounds (c.getX() + 24, c.getBottom() - 68, 100, 48);
    closeButton.setBounds (c.getRight() - 100, c.getBottom() - 68, 76, 48);
}

void PresetPanel::mouseMove (const juce::MouseEvent& e)
{
    int h = -1;
    const auto it = items();
    for (int i = 0; i < (int) it.size(); ++i) if (itemRow (i).contains (e.getPosition())) h = i;
    if (h != hot) { hot = h; repaint(); }
}

void PresetPanel::mouseUp (const juce::MouseEvent& e)
{
    if (! card().contains (e.getPosition())) { setVisible (false); return; }
    for (int i = 0; i <= styles::numStyles(); ++i)
        if (styleRow (i).contains (e.getPosition()))
        {
            const int s = i == styles::numStyles() ? -1 : i;
            if (s < 0 && ! ad::gate::userPresets (ed.proc.unlocked.load())) { setVisible (false); ed.openPro ("YOUR OWN PRESETS ARE IN THE UPGRADE"); return; }
            style = s; repaint(); return;
        }
    const auto it = items();
    for (int i = 0; i < (int) it.size(); ++i)
        if (itemRow (i).contains (e.getPosition()))
        {
            if (style < 0)
            {
                if (ed.proc.loadUserPreset (ed.proc.userPresets()[it[(size_t) i]])) { ed.laneChanged(); setVisible (false); }
                return;
            }
            if (! ed.proc.applyPreset (it[(size_t) i])) { setVisible (false); ed.openPro ("THIS PRESET IS IN THE UPGRADE"); return; }
            ed.laneChanged();
            repaint();
            return;
        }
}

void PresetPanel::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.62f));
    const auto c = card().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (c.translated (0, 8.0f).expanded (4.0f), 12.0f);
    g.setGradientFill (juce::ColourGradient (Pal::panelTop.brighter (0.04f), 0, c.getY(), Pal::panelBot, 0, c.getBottom(), false));
    g.fillRoundedRectangle (c, 10.0f);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawRoundedRectangle (c.reduced (0.5f), 10.0f, 1.0f);
    g.setFont (Fonts::silkBold (22.0f, 0.18f));
    g.setColour (Pal::silk);
    g.drawText ("PRESETS", (int) c.getX() + 24, (int) c.getY() + 20, 300, 30, juce::Justification::centredLeft);
    g.setFont (Fonts::silkMed (13.0f, 0.03f));
    g.setColour (Pal::silkLo);
    g.drawText ("Starting points: a groove, its swing and a kit search. Then press RANDOM / MUTATE to vary it.",
                (int) c.getX() + 150, (int) c.getY() + 26, (int) c.getWidth() - 174, 20, juce::Justification::centredRight);
    const bool u = ed.proc.unlocked.load();
    for (int i = 0; i <= styles::numStyles(); ++i)
    {
        auto r = styleRow (i).toFloat();
        const bool user = i == styles::numStyles();
        const int s = user ? -1 : i;
        const bool on = s == style;
        const bool locked = user ? ! ad::gate::userPresets (u) : ! ad::gate::style (i, u);
        g.setColour (on ? Pal::accent.withAlpha (0.16f) : juce::Colour (0xff1b1c1f));
        g.fillRoundedRectangle (r, 4.0f);
        if (on) { g.setColour (Pal::accent); g.fillRoundedRectangle (r.withWidth (3.0f), 1.5f); }
        g.setFont (Fonts::silkSemi (12.5f, 0.08f));
        g.setColour (on ? Pal::silk : Pal::silkMid);
        g.drawText (user ? juce::String ("MY PRESETS") : styles::get (i).name.toUpperCase(), r.withTrimmedLeft (12.0f), juce::Justification::centredLeft);
        if (locked) padlock (g, { r.getRight() - 18.0f, r.getY() + 6.5f, 9.0f, 11.0f }, Pal::silkLo);
    }
    const auto it = items();
    const auto user = ed.proc.userPresets();
    for (int i = 0; i < (int) it.size(); ++i)
    {
        auto r = itemRow (i).toFloat();
        g.setColour (i == hot ? juce::Colour (0xff2a2b30) : juce::Colour (0xff1b1c1f));
        g.fillRoundedRectangle (r, 5.0f);
        juce::String name, line;
        bool locked = false, current = false;
        if (style < 0) { name = user[it[(size_t) i]].getFileNameWithoutExtension(); line = "Your preset"; }
        else
        {
            const auto& pr = styles::preset (it[(size_t) i]);
            name = pr.name; line = pr.line;
            locked = ! ed.proc.presetAllowed (it[(size_t) i]);
            current = ed.proc.lastPreset == it[(size_t) i];
            if (juce::String (pr.kitSearch).isNotEmpty()) line << "  Kit search: \"" << pr.kitSearch << "\"";
        }
        g.setFont (Fonts::led (15.0f, 0.04f));
        g.setColour (current ? Pal::accent : Pal::silk);
        g.drawText (name.toUpperCase(), r.reduced (14.0f, 0.0f).withTrimmedBottom (18.0f).withTrimmedTop (4.0f), juce::Justification::centredLeft);
        g.setFont (Fonts::silkMed (12.0f, 0.02f));
        g.setColour (Pal::silkLo);
        g.drawFittedText (line, r.reduced (14.0f, 0.0f).withTrimmedTop (20.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
        if (locked) padlock (g, { r.getRight() - 22.0f, r.getY() + 13.0f, 10.0f, 13.0f }, Pal::silkLo);
    }
    if (it.empty())
    {
        g.setFont (Fonts::silkMed (14.0f, 0.03f));
        g.setColour (Pal::silkMid);
        g.drawText ("No presets saved yet. Name one below and press SAVE MY PRESET.", itemRow (0), juce::Justification::centredLeft);
    }
}

juce::AudioProcessorEditor* AutoDrumsAudioProcessor::createEditor()
{
    return new AutoDrumsAudioProcessorEditor (*this);
}
