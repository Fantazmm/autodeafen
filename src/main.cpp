#include <Geode/Geode.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <Geode/utils/Keyboard.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

#ifdef GEODE_IS_WINDOWS
#include <windows.h>
#endif

using namespace geode::prelude;

namespace {
#ifdef GEODE_IS_WINDOWS
    bool isExtendedVk(WORD vk) {
        switch (vk) {
            case VK_PRIOR: case VK_NEXT: case VK_END: case VK_HOME:
            case VK_LEFT: case VK_UP: case VK_RIGHT: case VK_DOWN:
            case VK_INSERT: case VK_DELETE:
            case VK_LWIN: case VK_RWIN:
            case VK_DIVIDE: case VK_NUMLOCK:
            case VK_RCONTROL: case VK_RMENU:
                return true;
            default:
                return false;
        }
    }

    void sendKey(WORD code, bool down) {
        INPUT in{};
        if (code == VK_MBUTTON || code == VK_XBUTTON1 || code == VK_XBUTTON2) {
            in.type = INPUT_MOUSE;
            if (code == VK_MBUTTON) {
                in.mi.dwFlags = down ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_MIDDLEUP;
            } else {
                in.mi.dwFlags = down ? MOUSEEVENTF_XDOWN : MOUSEEVENTF_XUP;
                in.mi.mouseData = (code == VK_XBUTTON1) ? XBUTTON1 : XBUTTON2;
            }
        } else {
            DWORD flags = down ? 0 : KEYEVENTF_KEYUP;
            if (isExtendedVk(code)) flags |= KEYEVENTF_EXTENDEDKEY;
            in.type = INPUT_KEYBOARD;
            in.ki.wVk = code;
            in.ki.wScan = static_cast<WORD>(MapVirtualKey(code, MAPVK_VK_TO_VSC));
            in.ki.dwFlags = flags;
        }
        SendInput(1, &in, sizeof(INPUT));
    }

    std::string cleanLower(std::string s) {
        s.erase(std::remove_if(s.begin(), s.end(),
            [](unsigned char c) { return std::isspace(c); }), s.end());
        std::transform(s.begin(), s.end(), s.begin(),
            [](unsigned char c) { return std::tolower(c); });
        return s;
    }

    // turns a Geode keybind into a list of Windows virtual keys:
    // modifiers first, the main key last
    bool buildCombo(Keybind const& kb, std::vector<WORD>& keys) {
        int code = static_cast<int>(kb.key);
        if (code <= 0 || code > 255) return false;

        // modifiers are read from the text form, e.g. "Ctrl+Shift+G"
        auto text = kb.toString();
        std::vector<std::string> tokens;
        size_t start = 0;
        while (start <= text.size()) {
            size_t plus = text.find('+', start);
            if (plus == std::string::npos) plus = text.size();
            tokens.push_back(cleanLower(text.substr(start, plus - start)));
            start = plus + 1;
        }

        // every token except the last one is a modifier
        for (size_t i = 0; i + 1 < tokens.size(); i++) {
            auto const& t = tokens[i];
            WORD vk = 0;
            if (t == "ctrl" || t == "control") vk = VK_CONTROL;
            else if (t == "shift") vk = VK_SHIFT;
            else if (t == "alt" || t == "opt" || t == "option") vk = VK_MENU;
            else if (t == "super" || t == "cmd" || t == "command"
                  || t == "win" || t == "windows") vk = VK_LWIN;
            if (vk != 0) keys.push_back(vk);
        }

        keys.push_back(static_cast<WORD>(code));
        return true;
    }

    void pressCombo() {
        auto binds = Mod::get()->getSettingValue<std::vector<Keybind>>("keybind");
        if (binds.empty()) {
            log::warn("Auto Mute: no keybind is set");
            return;
        }

        std::vector<WORD> keys;
        if (!buildCombo(binds.front(), keys)) {
            log::warn("Auto Mute: this keybind is not supported");
            return;
        }

        for (auto k : keys) sendKey(k, true);
        for (auto it = keys.rbegin(); it != keys.rend(); ++it) sendKey(*it, false);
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
    void onAutoMuteSettings(CCObject*) {
        openSettingsPopup(Mod::get(), false);
    }

    void addSettingsButton() {
        auto sprite = ButtonSprite::create("Auto Mute");
        sprite->setScale(0.6f);
        auto button = CCMenuItemSpriteExtra::create(
            sprite, this, menu_selector(AutoMutePause::onAutoMuteSettings));

        auto menu = CCMenu::create();
        menu->addChild(button);

        auto winSize = CCDirector::sharedDirector()->getWinSize();
        menu->setPosition({winSize.width - 55.f, 22.f});
        menu->setTouchPriority(this->getTouchPriority() - 1);
        this->addChild(menu, 100);
    }

    void customSetup() {
        PauseLayer::customSetup();

        if (!PlayLayer::get()) return;

        this->addSettingsButton();

        // unmute on pause only if the mod is the one that muted us
        if (Mod::get()->getSettingValue<bool>("on-pause") && isMutedByMod()) {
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
