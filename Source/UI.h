#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <algorithm>
#include <cmath>
#include "PluginProcessor.h"

namespace sp
{
using namespace juce;

inline const Colour kYellow { 0xfff5c518 };
inline const Colour kGold   { 0xffe0a800 };
inline const Colour kOrange { 0xffff8f1f };
inline const Colour kRed    { 0xffe8392c };
inline const Colour kPanel  { 0xff1b1b1e };
inline const Colour kEdge   { 0xff3c3c40 };

inline Font boldFont (float h, bool italic = false)
{
    return Font (FontOptions (h, italic ? (Font::bold | Font::italic) : Font::bold));
}

inline void outlinedText (Graphics& g, const String& s, Rectangle<float> r, const Font& f,
                          Colour fill, Colour line, int w = 2)
{
    g.setFont (f);
    g.setColour (line);
    for (int dx = -w; dx <= w; ++dx)
        for (int dy = -w; dy <= w; ++dy)
            if (dx != 0 || dy != 0)
                g.drawText (s, r.translated ((float) dx, (float) dy), Justification::centred, false);
    g.setColour (fill);
    g.drawText (s, r, Justification::centred, false);
}

//==============================================================================
class Knob : public Component
{
public:
    Knob (RangedAudioParameter& p, bool isBig)
        : param (p), big (isBig),
          attach (p, [this] (float v) { value = param.convertTo0to1 (v); repaint(); })
    {
        attach.sendInitialUpdate();
    }

    void mouseDown (const MouseEvent& e) override { attach.beginGesture(); lastY = (float) e.y; }
    void mouseDrag (const MouseEvent& e) override
    {
        const float dy = (float) e.y - lastY;
        lastY = (float) e.y;
        const float sens = e.mods.isShiftDown() ? 0.0015f : 0.006f;
        setNorm (value - dy * sens, true);
    }
    void mouseUp (const MouseEvent&) override { attach.endGesture(); }
    void mouseDoubleClick (const MouseEvent&) override
    {
        value = param.getDefaultValue();
        repaint();
        attach.setValueAsCompleteGesture (param.convertFrom0to1 (value));
    }
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
    {
        value = jlimit (0.f, 1.f, value + w.deltaY * (e.mods.isShiftDown() ? 0.02f : 0.1f));
        repaint();
        attach.setValueAsCompleteGesture (param.convertFrom0to1 (value));
    }

    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (2.f);
        const float R = jmin (b.getWidth(), b.getHeight()) * 0.5f;
        const auto c = b.getCentre();
        auto pt = [&] (float a, float r) { return Point<float> (c.x + r * std::sin (a), c.y - r * std::cos (a)); };

        g.setColour (Colour (0xff0f0f11));
        g.fillEllipse (c.x - R, c.y - R, 2 * R, 2 * R);
        g.setColour (kYellow);
        g.drawEllipse (c.x - R, c.y - R, 2 * R, 2 * R, big ? 4.f : 2.5f);

        const float a0 = -0.75f * MathConstants<float>::pi, a1 = -a0;
        const int N = big ? 30 : 18;
        for (int i = 0; i < N; ++i)
        {
            const float t = (float) i / (float) (N - 1);
            const float a = a0 + t * (a1 - a0);
            const auto p1 = pt (a, R * 0.72f), p2 = pt (a, R * 0.88f);
            g.setColour (t <= value + 0.001f ? kOrange : Colour (0xff4a4a50));
            g.drawLine (p1.x, p1.y, p2.x, p2.y, big ? 3.5f : 2.f);
        }

        // faceted metallic cap
        for (int pass = 0; pass < 2; ++pass)
        {
            const float cr = R * (pass == 0 ? 0.58f : 0.36f);
            const float lift = pass == 0 ? 0.f : 0.12f;
            const int F = 8;
            for (int f = 0; f < F; ++f)
            {
                const float A = (float) f * MathConstants<float>::twoPi / F + MathConstants<float>::pi / F;
                const float B = (float) (f + 1) * MathConstants<float>::twoPi / F + MathConstants<float>::pi / F;
                const float shade = jlimit (0.f, 1.f, 0.55f + 0.35f * std::cos ((A + B) * 0.5f - 0.9f) + lift);
                Path tri;
                tri.addTriangle (c, pt (A, cr), pt (B, cr));
                g.setColour (Colour::fromFloatRGBA (shade, shade, jmin (1.f, shade + 0.04f), 1.f));
                g.fillPath (tri);
            }
        }

        const float a = a0 + value * (a1 - a0);
        const auto p1 = pt (a, R * 0.10f), p2 = pt (a, R * 0.62f);
        g.setColour (kYellow);
        g.drawLine (p1.x, p1.y, p2.x, p2.y, big ? 7.f : 4.f);
        g.fillEllipse (p2.x - (big ? 3.5f : 2.f), p2.y - (big ? 3.5f : 2.f), big ? 7.f : 4.f, big ? 7.f : 4.f);
    }

private:
    void setNorm (float v, bool partOfGesture)
    {
        value = jlimit (0.f, 1.f, v);
        repaint();
        if (partOfGesture) attach.setValueAsPartOfGesture (param.convertFrom0to1 (value));
    }

    RangedAudioParameter& param;
    bool big;
    float value = 0.f, lastY = 0.f;
    ParameterAttachment attach;
};

//==============================================================================
class Readout : public Component
{
public:
    Readout (RangedAudioParameter& p, std::function<String (float)> f, Colour col = kOrange)
        : fmt (std::move (f)), colour (col),
          attach (p, [this] (float v) { text = fmt (v); repaint(); })
    {
        attach.sendInitialUpdate();
    }
    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour (Colour (0xff111113)); g.fillRoundedRectangle (b, 3.f);
        g.setColour (Colour (0xff2a2a2d)); g.drawRoundedRectangle (b.reduced (0.5f), 3.f, 1.f);
        g.setColour (colour); g.setFont (boldFont (13.f));
        g.drawText (text, getLocalBounds(), Justification::centred);
    }
private:
    std::function<String (float)> fmt;
    Colour colour;
    String text;
    ParameterAttachment attach;
};

//==============================================================================
class ChoiceRow : public Component
{
public:
    ChoiceRow (RangedAudioParameter& p, StringArray l)
        : labels (std::move (l)),
          attach (p, [this] (float v) { index = (int) std::lround (v); repaint(); })
    {
        attach.sendInitialUpdate();
    }
    void mouseDown (const MouseEvent& e) override
    {
        const int n = labels.size();
        const float w = ((float) getWidth() - 4.f * (float) (n - 1)) / (float) n;
        index = jlimit (0, n - 1, (int) ((float) e.x / (w + 4.f)));
        repaint();
        attach.setValueAsCompleteGesture ((float) index);
    }
    void paint (Graphics& g) override
    {
        const int n = labels.size();
        const float w = ((float) getWidth() - 4.f * (float) (n - 1)) / (float) n;
        for (int i = 0; i < n; ++i)
        {
            Rectangle<float> r ((float) i * (w + 4.f), 0.f, w, (float) getHeight());
            const bool on = (i == index);
            g.setColour (on ? Colour (0xffe6b422) : Colour (0xff2d2d30));
            g.fillRoundedRectangle (r, 3.f);
            g.setColour (on ? Colour (0xfff7d65a) : Colour (0xff3b3b3f));
            g.drawRoundedRectangle (r.reduced (0.5f), 3.f, 1.f);
            g.setColour (on ? Colour (0xff1a1400) : Colour (0xff8d8d94));
            g.setFont (boldFont (11.f));
            g.drawText (labels[i], r.toNearestInt(), Justification::centred);
        }
    }
private:
    StringArray labels;
    int index = 0;
    ParameterAttachment attach;
};

//==============================================================================
class ToggleBar : public Component
{
public:
    ToggleBar (RangedAudioParameter& p, String t)
        : text (std::move (t)),
          attach (p, [this] (float v) { on = v > 0.5f; repaint(); })
    {
        attach.sendInitialUpdate();
    }
    void mouseDown (const MouseEvent&) override
    {
        on = ! on;
        repaint();
        attach.setValueAsCompleteGesture (on ? 1.f : 0.f);
    }
    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour (on ? kOrange : Colour (0xff303033)); g.fillRoundedRectangle (b, 3.f);
        g.setColour (on ? Colour (0xffffb35c) : Colour (0xff414145)); g.drawRoundedRectangle (b.reduced (0.5f), 3.f, 1.f);
        g.setColour (Colour (0x30000000)); g.fillRect (b.removeFromBottom (4.f).reduced (1.f, 0.f));
        Rectangle<float> box (10.f, b.getCentreY() - 6.f, 12.f, 12.f);
        g.setColour (Colour (0xff141416)); g.fillRect (box);
        if (on) { g.setColour (kYellow); g.fillRect (box.reduced (2.5f)); }
        else    { g.setColour (Colour (0xff4b4b50)); g.drawRect (box, 1.f); }
        g.setColour (on ? Colour (0xff1a0e00) : Colour (0xffe4e4e6));
        g.setFont (boldFont (13.f));
        g.drawText (text, getLocalBounds().withTrimmedLeft (32), Justification::centredLeft);
    }
private:
    String text;
    bool on = false;
    ParameterAttachment attach;
};

//==============================================================================
class TriggerButton : public Component
{
public:
    explicit TriggerButton (RangedAudioParameter& p) : attach (p, [] (float) {}) {}
    void setLit (bool b) { if (b != lit) { lit = b; repaint(); } }
    void mouseDown (const MouseEvent&) override { pressed = true; repaint(); attach.beginGesture(); attach.setValueAsPartOfGesture (1.f); }
    void mouseUp   (const MouseEvent&) override { pressed = false; repaint(); attach.setValueAsPartOfGesture (0.f); attach.endGesture(); }
    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        const bool hot = pressed || lit;
        g.setColour (hot ? Colour (0xffb92a20) : kRed);
        g.fillRoundedRectangle (b, 3.f);
        g.setColour (Colour (hot ? 0x00ffffff : 0x28ffffff));
        g.fillRect (b.reduced (3.f).removeFromTop (3.f));
        g.setColour (Colour (0xff2a0a07)); g.drawRoundedRectangle (b.reduced (0.5f), 3.f, 1.5f);
        outlinedText (g, "TRIGGER", b.withTrimmedBottom (10.f), boldFont (24.f, true), Colours::white, Colour (0xff2a0a07), 2);
        g.setColour (Colour (0xffffc9c3)); g.setFont (boldFont (8.5f));
        g.drawText ("HOLD TO SPRAY", getLocalBounds().withTrimmedTop (getHeight() - 16), Justification::centred);
    }
private:
    bool pressed = false, lit = false;
    ParameterAttachment attach;
};

//==============================================================================
// The animated 3D voxel gun display
class GunView : public Component, private Timer
{
public:
    explicit GunView (SprayProcessor& p) : proc (p)
    {
        model = {
            // cx,cy,cz   sx,sy,sz   colour      bias   (muzzle points to -x)
            {  0.0f,  0.3f, 0.0f,  6.0f, 1.7f, 1.7f, Colour (0xff3f6fd6), 0.f },
            {  0.2f,  1.25f,0.0f,  5.6f, 0.3f, 1.3f, Colour (0xff9db6ef), 0.f },
            { -1.2f,  1.65f,0.0f,  0.6f, 0.5f, 0.6f, Colour (0xfff0f0f0), 0.f },
            { -3.7f,  0.45f,0.0f,  1.6f, 1.0f, 1.0f, Colour (0xff23232a), 0.f },
            { -5.1f,  0.45f,0.0f,  1.5f, 0.6f, 0.6f, Colour (0xffe8e8ec), 0.f },
            {  1.0f, -1.9f, 0.0f,  1.3f, 2.8f, 1.3f, Colour (0xff3f6fd6), 0.f },
            {  1.0f, -3.5f, 0.0f,  1.5f, 0.6f, 1.5f, Colour (0xff23232a), 0.f },
            {  3.3f,  0.3f, 0.0f,  0.5f, 1.7f, 1.7f, Colour (0xff23232a), 0.f },
            {  4.3f,  1.0f, 0.6f,  1.7f, 0.3f, 0.3f, Colour (0xff23232a), 0.f },
            {  4.3f,  1.0f,-0.6f,  1.7f, 0.3f, 0.3f, Colour (0xff23232a), 0.f },
            {  4.3f, -0.1f, 0.6f,  1.7f, 0.3f, 0.3f, Colour (0xff23232a), 0.f },
            {  4.3f, -0.1f,-0.6f,  1.7f, 0.3f, 0.3f, Colour (0xff23232a), 0.f },
            {  0.4f,  0.3f, 0.86f, 1.5f, 0.45f,0.05f,Colour (0xff111114), 0.6f },
            {  0.4f,  0.3f,-0.86f, 1.5f, 0.45f,0.05f,Colour (0xff111114), 0.6f },
        };
        setOpaque (true);
        startTimerHz (60);
    }

    void noteKnobTouched() { if (hintStage == 0) { hintStage = 1; hintTimer = 1.2f; } }
    void mouseDown (const MouseEvent&) override { startSpin(); }

    void paint (Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        const float k = (float) getWidth() / 616.f;

        g.setGradientFill (ColourGradient (Colour (0xfffbe8b0), b.getCentreX(), b.getCentreY() * 0.85f,
                                           Colour (0xffe6a93f), 0.f, 0.f, true));
        g.fillRect (b);

        // floating shadow
        const float sw = 230.f * k * (1.f - 0.06f * std::sin (time * 1.3f));
        const float sy = b.getHeight() * 0.80f;
        g.setColour (Colour (0x28503010)); g.fillEllipse (b.getCentreX() - sw * 0.5f, sy - 13.f * k, sw, 26.f * k);
        g.setColour (Colour (0x30503010)); g.fillEllipse (b.getCentreX() - sw * 0.35f, sy - 8.f * k, sw * 0.7f, 16.f * k);

        drawGun (g);

        for (auto& s : smokes)
        {
            const float a = jlimit (0.f, 1.f, s.life / s.maxLife);
            g.setColour (Colour::fromFloatRGBA (0.45f, 0.42f, 0.4f, 0.45f * a));
            g.fillEllipse (s.p.x - s.r, s.p.y - s.r, s.r * 2.f, s.r * 2.f);
        }
        for (auto& p : particles)
        {
            const float a = jlimit (0.f, 1.f, p.life / 0.25f);
            g.saveState();
            g.addTransform (AffineTransform::rotation (p.rot, p.p.x, p.p.y));
            g.setColour (p.col.withAlpha (a));
            g.fillRect (p.p.x - p.w * 0.5f, p.p.y - p.h * 0.5f, p.w, p.h);
            g.restoreState();
        }
        for (auto& f : flashes) drawFlash (g, f);

        for (auto& pp : pops)
        {
            const float t = pp.age;
            float scale = t < 0.15f ? 0.4f + (t / 0.15f) * 0.75f : (t < 0.25f ? 1.15f - (t - 0.15f) * 1.5f : 1.0f);
            const float alpha = jlimit (0.f, 1.f, (pp.life - t) / 0.3f);
            g.saveState();
            g.addTransform (AffineTransform::rotation (pp.rot, pp.pos.x, pp.pos.y));
            outlinedText (g, pp.text, Rectangle<float> (0.f, 0.f, 520.f * k, 90.f * k).withCentre (pp.pos),
                          boldFont (pp.size * scale, true), pp.col.withAlpha (alpha), Colour (0xff111111).withAlpha (alpha), 3);
            g.restoreState();
        }

        if (hintAlpha > 0.01f)
            outlinedText (g, hintText, Rectangle<float> (0.f, 0.f, 420.f * k, 44.f * k).withCentre ({ b.getCentreX(), b.getHeight() - 38.f * k }),
                          boldFont (26.f * k), Colours::white.withAlpha (hintAlpha), Colour (0xff1a1a1a).withAlpha (hintAlpha), 2);

        g.setColour (Colour (0xff262626));
        g.drawRect (getLocalBounds(), 3);
    }

private:
    struct V3 { float x, y, z; };
    struct Box { float cx, cy, cz, sx, sy, sz; Colour col; float bias; };
    struct Face { Point<float> pts[4]; float depth; Colour col; };
    struct Particle { Point<float> p, v; float rot, rotV, life, w, h, grav; Colour col; };
    struct Smoke { Point<float> p, v; float r, life, maxLife; };
    struct Flash { Point<float> p; float life, size, rot; };
    struct Pop { String text; Colour col; Point<float> pos; float age, life, rot, size; };

    // ---- transform ----
    float cyaw = 1, syaw = 0, ctilt = 1, stilt = 0, croll = 1, sroll = 0, cview = 1, sview = 0;
    float ox = 0, oy = 0, focal = 600, camDist = 18.f;

    V3 rot (V3 p) const
    {
        float y = p.y * croll - p.z * sroll, z = p.y * sroll + p.z * croll, x = p.x;
        float x2 = x * ctilt - y * stilt, y2 = x * stilt + y * ctilt;
        float x3 = x2 * cyaw + z * syaw, z3 = -x2 * syaw + z * cyaw;
        float y4 = y2 * cview - z3 * sview, z4 = y2 * sview + z3 * cview;
        return { x3, y4, z4 };
    }
    Point<float> proj (V3 p) const
    {
        const auto q = rot (p);
        const float s = focal / (camDist - q.z);
        return { ox + q.x * s, oy - q.y * s };
    }

    void setupTransform()
    {
        const float k = (float) getWidth() / 616.f;
        const float yaw  = 0.45f + 0.18f * std::sin (time * 0.6f) + spinAngle + contAngle;
        const float tilt = 0.05f * std::sin (time * 0.9f) - tiltKick;
        const float roll = 0.05f * std::sin (time * 0.7f + 1.f);
        const float view = 0.35f;
        cyaw = std::cos (yaw); syaw = std::sin (yaw);
        ctilt = std::cos (tilt); stilt = std::sin (tilt);
        croll = std::cos (roll); sroll = std::sin (roll);
        cview = std::cos (view); sview = std::sin (view);
        ox = (float) getWidth() * 0.5f;
        oy = (float) getHeight() * 0.45f + 7.f * k * std::sin (time * 1.3f);
        focal = 33.f * k * camDist;
    }

    void drawGun (Graphics& g)
    {
        faces.clear();
        const V3 L { -0.4f, 0.8f, 0.6f };
        const float Ll = std::sqrt (L.x * L.x + L.y * L.y + L.z * L.z);
        const float recoilUnits = recoil * 1.1f;

        for (auto& bx : model)
        {
            const float c[3] = { bx.cx + recoilUnits, bx.cy, bx.cz };
            const float h[3] = { bx.sx * 0.5f, bx.sy * 0.5f, bx.sz * 0.5f };
            for (int axis = 0; axis < 3; ++axis)
                for (int s = -1; s <= 1; s += 2)
                {
                    float nv[3] = { 0, 0, 0 }; nv[axis] = (float) s;
                    const auto n = rot ({ nv[0], nv[1], nv[2] });
                    if (n.z <= 0.02f) continue;

                    const int u = (axis + 1) % 3, v = (axis + 2) % 3;
                    static const int su[4] = { -1, 1, 1, -1 }, sv[4] = { -1, -1, 1, 1 };
                    Face f; f.depth = 0.f;
                    for (int i = 0; i < 4; ++i)
                    {
                        float p[3] = { c[0], c[1], c[2] };
                        p[axis] += (float) s * h[axis];
                        p[u] += (float) su[i] * h[u];
                        p[v] += (float) sv[i] * h[v];
                        const auto q = rot ({ p[0], p[1], p[2] });
                        const float sc = focal / (camDist - q.z);
                        f.pts[i] = { ox + q.x * sc, oy - q.y * sc };
                        f.depth += q.z * 0.25f;
                    }
                    f.depth += bx.bias;
                    const float dl = jmax (0.f, (n.x * L.x + n.y * L.y + n.z * L.z) / Ll);
                    f.col = bx.col.withMultipliedBrightness (0.55f + 0.45f * dl);
                    faces.push_back (f);
                }
        }
        std::sort (faces.begin(), faces.end(), [] (const Face& a, const Face& b) { return a.depth < b.depth; });
        for (auto& f : faces)
        {
            Path p;
            p.startNewSubPath (f.pts[0]); p.lineTo (f.pts[1]); p.lineTo (f.pts[2]); p.lineTo (f.pts[3]); p.closeSubPath();
            g.setColour (f.col); g.fillPath (p);
            g.setColour (Colour (0x55000000)); g.strokePath (p, PathStrokeType (1.f));
        }
    }

    void drawFlash (Graphics& g, const Flash& f)
    {
        const float a = jlimit (0.f, 1.f, f.life / 0.12f);
        const float R = f.size * (0.6f + 0.6f * a);
        Path p;
        const int pts = 8;
        for (int i = 0; i < pts * 2; ++i)
        {
            const float ang = f.rot + (float) i * MathConstants<float>::pi / pts;
            const float r = (i % 2 == 0) ? R : R * 0.42f;
            const Point<float> q (f.p.x + std::cos (ang) * r, f.p.y + std::sin (ang) * r);
            if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
        }
        p.closeSubPath();
        g.setColour (Colour (0xffff8f1f).withAlpha (a)); g.fillPath (p);
        g.setColour (Colour (0xfff9d83a).withAlpha (a)); g.fillPath (p, AffineTransform::scale (0.7f, 0.7f, f.p.x, f.p.y));
        g.setColour (Colours::white.withAlpha (a));      g.fillEllipse (f.p.x - R * 0.2f, f.p.y - R * 0.2f, R * 0.4f, R * 0.4f);
    }

    // ---- effects ----
    void spawnShot (int n)
    {
        const float k = (float) getWidth() / 616.f;
        recoil = jmin (1.f, recoil + 0.5f);
        tiltKick = jmin (0.25f, tiltKick + 0.08f);

        const auto muzzle = proj ({ -5.9f, 0.45f, 0.f });
        flashes.push_back ({ muzzle, 0.12f, 46.f * k, rnd.nextFloat() * 6.28f });
        if (flashes.size() > 6) flashes.erase (flashes.begin());

        if ((shotsFx++ & 1) == 0)
            smokes.push_back ({ muzzle, { (-50.f - rnd.nextFloat() * 40.f) * k, (-30.f - rnd.nextFloat() * 30.f) * k },
                                10.f * k, 0.9f, 0.9f });

        const auto port = proj ({ 0.6f, 1.3f, 0.6f });
        for (int i = 0; i < n; ++i)
            particles.push_back ({ port, { (80.f + rnd.nextFloat() * 170.f) * k, -(130.f + rnd.nextFloat() * 170.f) * k },
                                   rnd.nextFloat() * 6.28f, (rnd.nextFloat() - 0.5f) * 30.f, 1.1f, 9.f * k, 4.5f * k, 900.f * k,
                                   Colour (0xffe8b830) });
        for (int i = 0; i < 3; ++i)
            particles.push_back ({ muzzle, { (rnd.nextFloat() - 0.7f) * 260.f * k, (rnd.nextFloat() - 0.5f) * 220.f * k },
                                   rnd.nextFloat() * 6.28f, 0.f, 0.3f, 4.f * k, 4.f * k, 0.f,
                                   rnd.nextBool() ? Colour (0xfff9d83a) : Colour (0xffff8f1f) });
        while (particles.size() > 160) particles.erase (particles.begin());
        while (smokes.size() > 30) smokes.erase (smokes.begin());
    }

    void addPop (const String& t, float yFrac, float size)
    {
        static const Colour cols[] = { Colour (0xffffd23c), Colour (0xffff8a1f), Colour (0xff58e04a), Colour (0xffff5fb4) };
        const float k = (float) getWidth() / 616.f;
        pops.push_back ({ t, cols[popColour++ % 4],
                          { (float) getWidth() * 0.5f + (rnd.nextFloat() - 0.5f) * 120.f * k, (float) getHeight() * yFrac },
                          0.f, 1.0f, (rnd.nextFloat() - 0.5f) * 0.25f, size * k });
        if (pops.size() > 3) pops.erase (pops.begin());
    }

    void startSpin()
    {
        if (spinning || contSpin) return;
        spinning = true; spinT = 0.f; spinFx = 0.f;
        addPop ("FULL SPIN!", 0.17f, 52.f);
    }

    void timerCallback() override
    {
        const float dt = 1.f / 60.f;
        time += dt;
        recoil *= 0.84f; tiltKick *= 0.86f;

        if (spinning)
        {
            spinT += dt / 1.25f;
            const float t = jmin (1.f, spinT);
            const float e = t < 0.5f ? 4.f * t * t * t : 1.f - std::pow (-2.f * t + 2.f, 3.f) / 2.f;
            spinAngle = e * MathConstants<float>::twoPi;
            spinFx -= dt;
            if (spinFx <= 0.f) { spinFx = 0.11f; setupTransform(); spawnShot (1); }
            if (spinT >= 1.f) { spinning = false; spinAngle = 0.f; }
        }
        setupTransform();

        const int sc = proc.engine.hitCount.load();
        int delta = sc - lastShots; lastShots = sc;
        const bool fire = proc.engine.firing.load();
        const int fm = (int) proc.apvts.getRawParameterValue ("firemode")->load();
        if (fire && ! wasFire)
        {
            static const char* names[] = { "AUTO!", "RAPID!", "RANDOM!", "FULL SPIN!" };
            addPop (names[jlimit (0, 3, fm)], 0.17f, 56.f);
        }
        // FULL SPIN mode: the gun spins continuously while firing, faster as the chopping intensifies
        if (fire && fm == 3)
        {
            const float target = 5.f + 14.f * proc.engine.intensity.load();
            spinVel += (target - spinVel) * 0.08f;
            contSpin = true;
        }
        else if (contSpin)
        {
            spinVel *= 0.95f;
            if (spinVel < 1.2f)
            {
                // ease to the nearest full turn so it settles back into its floating pose
                const float tp = MathConstants<float>::twoPi;
                const float target = std::ceil (contAngle / tp) * tp;
                contAngle += (target - contAngle) * 0.15f;
                if (std::abs (target - contAngle) < 0.01f) { contAngle = 0.f; spinVel = 0.f; contSpin = false; }
            }
        }
        if (contSpin) contAngle += spinVel * dt;
        wasFire = fire;
        if (delta > 0) spawnShot (jmin (delta, 3));

        for (auto& p : particles) { p.p += p.v * dt; p.v.y += p.grav * dt; p.rot += p.rotV * dt; p.life -= dt; }
        particles.erase (std::remove_if (particles.begin(), particles.end(), [] (const Particle& p) { return p.life <= 0.f; }), particles.end());
        for (auto& s : smokes) { s.p += s.v * dt; s.r += 28.f * dt; s.life -= dt; }
        smokes.erase (std::remove_if (smokes.begin(), smokes.end(), [] (const Smoke& s) { return s.life <= 0.f; }), smokes.end());
        for (auto& f : flashes) f.life -= dt;
        flashes.erase (std::remove_if (flashes.begin(), flashes.end(), [] (const Flash& f) { return f.life <= 0.f; }), flashes.end());
        for (auto& p : pops) p.age += dt;
        pops.erase (std::remove_if (pops.begin(), pops.end(), [] (const Pop& p) { return p.age >= p.life; }), pops.end());

        // hint text
        if (hintStage == 0) { hintText = "TURN THE KNOB"; hintAlpha = 1.f; }
        else if (hintStage == 1)
        {
            hintAlpha = jmax (0.f, hintAlpha - 3.f * dt);
            hintTimer -= dt;
            if (hintTimer <= 0.f) { hintStage = 2; hintTimer = 3.5f; hintText = "TAP FULL SPIN!!"; hintAlpha = 0.f; }
        }
        else if (hintStage == 2)
        {
            hintTimer -= dt;
            const float target = hintTimer > 0.4f ? 1.f : jmax (0.f, hintTimer / 0.4f);
            hintAlpha += jlimit (-4.f * dt, 4.f * dt, target - hintAlpha);
            if (hintTimer <= 0.f) { hintStage = 3; hintAlpha = 0.f; }
        }
        repaint();
    }

    SprayProcessor& proc;
    std::vector<Box> model;
    std::vector<Face> faces;
    std::vector<Particle> particles;
    std::vector<Smoke> smokes;
    std::vector<Flash> flashes;
    std::vector<Pop> pops;
    Random rnd;

    float spinVel = 0.f, contAngle = 0.f; bool contSpin = false;
    float time = 0.f, recoil = 0.f, tiltKick = 0.f, spinAngle = 0.f, spinT = 0.f, spinFx = 0.f;
    bool spinning = false, wasFire = false;
    int lastShots = 0, shotsFx = 0, popColour = 0;
    int hintStage = 0; float hintTimer = 0.f, hintAlpha = 1.f; String hintText { "TURN THE KNOB" };
};

} // namespace sp
