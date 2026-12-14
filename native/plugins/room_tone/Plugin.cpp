/*
 * NULL JSFX - Room Tone (VST3/CLAP), DSP side
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * 4.3: the learnt profile in the state "roomtoneprofile" (RoomToneState.hpp). setState() decodes
 * it here and hands it to process() without a lock (NullMailbox.hpp), which applies it at the
 * block start like the JSFX's @serialize; getState() reads the profile in use from a snapshot.
 */

#include "RoomToneSliders.hpp"
#include "RoomToneState.hpp"
#include "NullMailbox.hpp"

#include <cstring>

START_NAMESPACE_DISTRHO

class PluginRoomTone : public RoomToneBase
{
public:
    PluginRoomTone()
    {
        fDsp.setView(&view);
        fDsp.setSnapshot(&fSnap);
        init(getSampleRate());
    }

protected:
    const char* getLabel() const override { return "RoomTone"; }
    const char* getDescription() const override
    {
        return "Learns the room tone and fills the gaps of the dialogue with new noise of the same spectrum.";
    }
    int64_t getUniqueId() const override { return d_cconst('N', 'R', 't', 'n'); }

    void valueChanged(uint32_t, double) override { update(); }

    // like the JSFX's @init: the learnt profile survives unless the sample rate changes
    void onActivate() override { init(getSampleRate()); }

    void sampleRateChanged(double newSampleRate) override { init(newSampleRate); }

    String getState(const char* key) const override
    {
        if (std::strcmp(key, "roomtoneprofile") == 0)
            return String(nullrt::encodeProfile(fSnap.read()).c_str());
        return String();
    }

    void setState(const char* key, const char* value) override
    {
        if (std::strcmp(key, "roomtoneprofile") != 0)
            return;
        // an empty or damaged string is no saved profile: nothing changes, as in the JSFX
        nullrt::SavedProfile* s = new nullrt::SavedProfile();
        if (!nullrt::decodeProfile(value, *s))
        {
            delete s;
            return;
        }
        fMail.post(s);
    }

    void process(const float** inputs, float** outputs, uint32_t frames) override
    {
        if (nullrt::SavedProfile* m = fMail.take())
        {
            fDsp.takeSaved(*m);
            fMail.giveBack(m);
        }
        fDsp.process(inputs[0], inputs[1], outputs[0], outputs[1], frames);
    }

private:
    void init(double sr)
    {
        fDsp.setSampleRate(sr);
        update();
    }

    void update()
    {
        double v[nullrt::kNumSliders];
        for (uint32_t i = 0; i < nullrt::kNumSliders; ++i)
            v[i] = value(i);
        nullrt::apply(fDsp, v);
    }

    nullrt::RoomTone fDsp;
    nullrt::ProfileSnapshot fSnap;
    nulljsfx::Mailbox<nullrt::SavedProfile> fMail;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginRoomTone)
};

Plugin* createPlugin()
{
    return new PluginRoomTone();
}

END_NAMESPACE_DISTRHO
