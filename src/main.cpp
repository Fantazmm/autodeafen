#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <algorithm>
#include <cctype>
#include <vector>

#ifdef GEODE_IS_WINDOWS
#include <windows.h>
#endif

using namespace geode::prelude;

namespace {
#ifdef GEODE_IS_WINDOWS
    WORD parseKey(std::string s) {
        s.erase(std::remove_if(s.begin(), s.end(),
            [](unsigned char c) { return std::isspace(c); }), s.end());
        std::transform(s.begin(), s.end(), s.begin(),
            [](unsigned char c) { return std::toupper(c); });

        if (s.size() == 1) {
            char c = s[0];
            if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
                return static_cast<WORD>(c);
            }
        }
        if (s.size() >= 2 && s[0] == 'F') {
            try {
                int n = std::stoi(s.substr(1));
                if (n >= 1 && n <= 24) return static_cast<WORD>(VK_F1 + (n - 1));
            } catch (...) {}
        }
        return 0;
    }

    void sendKey(WORD vk, bool down) {
        INPUT in{};
        in.type = INPUT_KEYBOARD;
        in.ki.wVk = vk;
        in.ki.wScan = static_cast<WORD>(MapVirtualKey(vk, MAPVK_VK_TO_VSC));
        in.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
        SendInput(1, &in, sizeof(INPUT));
    }

    void pressCombo() {
        auto key = parseKey(Mod::get()->getSettingValue<std::string>("key"));
        if (key == 0) {
            log::warn("Auto Mute: unknown key in settings");
            return;
        }

        std::vector<WORD> mods;
        if (Mod::get()->getSettingValue<bool>("ctrl"))  mods.push_back(VK_CONTROL);
        if (Mod::get()->getSettingValue<bool>("shift")) mods.push_back(VK_SHIFT);
        if (Mod::get()->getSettingValue<bool>("alt"))   mods.push_back(VK_MENU);

        for (auto m : mods) sendKey(m, true);
        sendKey(key, true);
        sendKey(key, false);
        for (auto it = mods.rbegin(); it != mods.rend(); ++it) sendKey(*it, false);
    }
#else
    void pressCombo() {}
#endif

    // how many times the key was pressed during the current attempt
    int g_presses = 0;
    // true if the pause menu press has not been undone yet
    bool g_pausePressed = false;

    void pressBind() {
        pressCombo();
        g_presses++;
    }

    // odd number of presses = the mod has muted us
    bool isMutedByMod() {
        return g_presses % 2 != 0;
    }

    // if the key was pressed an odd number of times, press once more to undo it
    void restoreBind() {
        if (isMutedByMod()) pressCombo();
        g_presses = 0;
        g_pausePressed = false;
    }
}

class $modify(AutoMutePL, PlayLayer) {
    struct Fields {
        bool first = false;
        bool second = false;
    };

    void resetLevel() {
        PlayLayer::resetLevel();
        restoreBind();

        // skip points that are already behind us (practice checkpoints)
        double cur = this->getCurrentPercent();
        double p1 = Mod::get()->getSettingValue<double>("percent");
        double p2 = Mod::get()->getSettingValue<double>("percent2");
        m_fields->first = (p1 <= 0.0) || (cur >= p1);
        m_fields->second = (p2 <= 0.0) || (cur >= p2);
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);

        double cur = this->getCurrentPercent();
        double p1 = Mod::get()->getSettingValue<double>("percent");
        double p2 = Mod::get()->getSettingValue<double>("percent2");

        if (!m_fields->first && p1 > 0.0 && cur >= p1) {
            m_fields->first = true;
            pressBind();
        }
        if (!m_fields->second && p2 > 0.0 && cur >= p2) {
            m_fields->second = true;
            pressBind();
        }
    }

    void levelComplete() {
        PlayLayer::levelComplete();
        restoreBind();
    }

    void onQuit() {
        restoreBind();
        PlayLayer::onQuit();
    }
};

class $modify(AutoMutePause, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        // unmute on pause only if the mod is the one that muted us
        if (PlayLayer::get()
            && Mod::get()->getSettingValue<bool>("on-pause")
            && isMutedByMod()) {
            pressBind();
            g_pausePressed = true;
        }
    }

    void onResume(CCObject* sender) {
        PauseLayer::onResume(sender);

        // mute again only if the pause unmuted us
        if (g_pausePressed && Mod::get()->getSettingValue<bool>("on-resume")) {
            pressBind();
        }
        g_pausePressed = false;
    }
};
