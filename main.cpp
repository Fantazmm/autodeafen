#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <sstream>
#include <algorithm>

using namespace geode::prelude;

class $modify(ClickPL, PlayLayer) {
    struct Fields {
        std::vector<float> points;
        size_t next = 0;
        int releaseIn = 0;
    };

    void loadPoints() {
        auto& f = m_fields;
        f->points.clear();
        f->next = 0;
        f->releaseIn = 0;

        auto str = Mod::get()->getSettingValue<std::string>("percents");
        std::stringstream ss(str);
        std::string tok;
        while (std::getline(ss, tok, ',')) {
            try { f->points.push_back(std::stof(tok)); } catch (...) {}
        }
        std::sort(f->points.begin(), f->points.end());

        // skip points already behind us (e.g. starting from practice checkpoint)
        float cur = this->getCurrentPercent();
        while (f->next < f->points.size() && f->points[f->next] <= cur) f->next++;
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        this->loadPoints();
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        auto& f = m_fields;

        // release the button
        if (f->releaseIn > 0 && --f->releaseIn == 0) {
            this->handleButton(false, 1, true);
        }

        // press at the chosen percent
        float cur = this->getCurrentPercent();
        while (f->next < f->points.size() && cur >= f->points[f->next]) {
            this->handleButton(true, 1, true);
            f->releaseIn = Mod::get()->getSettingValue<int64_t>("hold-frames");
            f->next++;
        }
    }
};
