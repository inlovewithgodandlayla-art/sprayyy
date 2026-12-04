#include "PluginEditor.h"

using namespace juce;
using namespace sp;

static String pct (float v) { return String (roundToInt (v * 100.f)) + "%"; }

SprayEditor::SprayEditor (SprayProcessor& p)
    : AudioProcessorEditor (&p), proc (p), gun (p),
      mSat (P ("saturation"), "SATURATION"), mPan (P ("autopan"), "AUTO PAN"),
      mRic (P ("ricochet"), "RICOCHET"), mPitch (P ("pitchdrop"), "PITCH DROP"),
      trig (P ("trigger")),
      chaosKnob (P ("chaos"), true), mixKnob (P ("mix"), false), depthKnob (P ("depth"), false),
      chaosRead (P ("chaos"), pct), mixRead (P ("mix"), pct), depthRead (P ("depth"), pct),
      rateRow (P ("rate"), { "1/4", "1/8", "1/16", "1/32", "1/64" }),
      panRateRow (P ("panrate"), { "1/1", "1/2", "1/4", "1/8", "1/16" }),
      shapeRow (P ("panshape"), { "SMOOTH", "HARD" }),
      ricRow (P ("rictime"), { "1/32", "1/16", "1/8", "1/4" }),
      fireRow (P ("firemode"), { "AUTOMATIC", "RAPID", "RANDOM", "FULL SPIN" })
{
    for (Component* c : std::initializer_list<Component*> { &gun, &mSat, &mPan, &mRic, &mPitch, &trig,
                                                           &chaosKnob, &mixKnob, &depthKnob,
                                                           &chaosRead, &mixRead, &depthRead,
                                                           &rateRow, &panRateRow, &shapeRow, &ricRow, &fireRow })
        addAndMakeVisible (c);

    lastChaos = proc.apvts.getRawParameterValue ("chaos")->load();
    setSize (640, 868);
    startTimerHz (30);
}

void SprayEditor::resized()
{
    headerR = { 14, 14, 612, 64 };
    gun.setBounds (14, 86, 612, 438);
    fireR   = { 14, 532, 612, 44 };
    fireRow.setBounds (fireR.getX() + 66, fireR.getY() + 9, fireR.getWidth() - 78, 26);
    leftR   = { 14,  584, 196, 274 };
    centerR = { 218, 584, 196, 274 };
    rightR  = { 422, 584, 204, 274 };

    // left
    for (int i = 0; i < 4; ++i)
    {
        Component* bars[] = { &mSat, &mPan, &mRic, &mPitch };
        bars[i]->setBounds (leftR.getX() + 12, leftR.getY() + 26 + i * 46, 172, 38);
    }
    trig.setBounds (leftR.getX() + 12, leftR.getY() + 212, 172, 50);

    // center
    chaosKnob.setBounds (centerR.getX() + 31, centerR.getY() + 10, 134, 134);
    chaosRead.setBounds (centerR.getX() + 58, centerR.getY() + 166, 80, 20);
    mixKnob.setBounds   (centerR.getX() + 30, centerR.getY() + 194, 46, 46);
    mixRead.setBounds   (centerR.getX() + 84, centerR.getY() + 212, 74, 22);

    // right
    const int x0 = rightR.getX() + 12, y = rightR.getY();
    stateR = { x0, y + 20, 180, 28 };
    rateRow.setBounds    (x0, y + 68, 180, 26);
    panRateRow.setBounds (x0, y + 114, 180, 26);
    depthKnob.setBounds  (x0, y + 146, 40, 40);
    depthRead.setBounds  (x0 + 48, y + 164, 70, 20);
    shapeRow.setBounds   (x0, y + 192, 180, 26);
    ricRow.setBounds     (x0, y + 238, 180, 26);
}

void SprayEditor::paint (Graphics& g)
{
    g.fillAll (Colour (0xff141416));
    g.setColour (Colour (0xff2b2b2e)); g.drawRect (getLocalBounds().reduced (6), 3);

    // header with diagonal stripes
    g.saveState();
    g.reduceClipRegion (headerR);
    g.setColour (kYellow); g.fillRect (headerR);
    g.setColour (kGold.withAlpha (0.45f));
    for (int x = headerR.getX() - headerR.getHeight(); x < headerR.getRight(); x += 14)
        g.drawLine ((float) x, (float) headerR.getBottom(), (float) (x + headerR.getHeight()), (float) headerR.getY(), 5.f);
    g.restoreState();
    outlinedText (g, "SPRAY", headerR.toFloat().withTrimmedLeft (10.f).withWidth (210.f), boldFont (48.f, true),
                  Colours::white, Colour (0xff1a1a1a), 3);
    g.setColour (Colour (0xff3a2f00)); g.setFont (boldFont (11.f));
    g.drawText ("GUN-TRIGGERED VOCAL STUTTER", headerR.withTrimmedRight (14), Justification::centredRight);

    // fire-mode strip
    g.setColour (kPanel); g.fillRoundedRectangle (fireR.toFloat(), 4.f);
    g.setColour (kEdge);  g.drawRoundedRectangle (fireR.toFloat().reduced (0.5f), 4.f, 1.5f);
    g.setColour (Colour (0xffe8e8ea)); g.setFont (boldFont (10.f));
    g.drawText ("FIRE MODE", fireR.getX() + 12, fireR.getY(), 60, fireR.getHeight(), Justification::centredLeft);

    // panels
    for (auto r : { leftR, centerR, rightR })
    {
        g.setColour (kPanel); g.fillRoundedRectangle (r.toFloat(), 4.f);
        g.setColour (kEdge);  g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 4.f, 1.5f);
    }

    auto label = [&g] (const String& t, int x, int y, int w)
    {
        g.setColour (Colour (0xffe8e8ea)); g.setFont (boldFont (10.f));
        g.drawText (t, x, y, w, 12, Justification::centredLeft);
    };
    label ("MODES", leftR.getX() + 12, leftR.getY() + 8, 100);

    g.setColour (Colour (0xffe8e8ea)); g.setFont (boldFont (15.f, true));
    g.drawText ("CHAOS", centerR.getX(), centerR.getY() + 147, centerR.getWidth(), 18, Justification::centred);
    label ("MIX", centerR.getX() + 84, centerR.getY() + 196, 60);
    g.setColour (Colour (0xff7d7d84)); g.setFont (Font (FontOptions (8.5f)));
    g.drawFittedText ("drag up/down  -  scroll  -  shift = fine  -  double-click = reset",
                      centerR.getX() + 10, centerR.getY() + 246, centerR.getWidth() - 20, 22, Justification::centred, 2);

    const int x0 = rightR.getX() + 12, y = rightR.getY();
    label ("STATE", x0, y + 8, 100);
    g.setColour (lastFiring ? kRed : kOrange); g.setFont (boldFont (28.f, true));
    g.drawText (lastFiring ? "FIRE!" : "SAFE", stateR, Justification::centredLeft);
    label ("TRIGGER RATE", x0, y + 54, 120);
    label ("AUTO PAN", x0, y + 100, 120);
    label ("DEPTH", x0 + 48, y + 150, 60);
    label ("RICOCHET TIME", x0, y + 224, 120);
}

void SprayEditor::timerCallback()
{
    const bool f = proc.engine.firing.load();
    if (f != lastFiring) { lastFiring = f; trig.setLit (f); repaint (stateR.expanded (4)); }

    const float c = proc.apvts.getRawParameterValue ("chaos")->load();
    if (std::abs (c - lastChaos) > 1e-4f) { lastChaos = c; gun.noteKnobTouched(); }
}
