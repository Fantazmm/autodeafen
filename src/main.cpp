#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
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
}

class $modify(AutoMutePL, PlayLayer) {
    struct Fields {
        bool muted = false;
        bool triggered = false;
    };

    void unmuteIfNeeded() {
        if (m_fields->muted) {
            pressCombo();
            m_fields->muted = false;
        }
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        this->unmuteIfNeeded();
        m_fields->triggered = false;
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);

        if (m_fields->triggered) return;

        double target = Mod::get()->getSettingValue<double>("percent");
        if (this->getCurrentPercent() >= target) {
            pressCombo();
            m_fields->muted = true;
            m_fields->triggered = true;
        }
    }

    void levelComplete() {
        PlayLayer::levelComplete();
        this->unmuteIfNeeded();
    }

    void onQuit() {
        this->unmuteIfNeeded();
        PlayLayer::onQuit();
    }
};
