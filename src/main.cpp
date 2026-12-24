#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <ctime>
#include <random>
using namespace geode::prelude;

static constexpr int BLOCK = 1, SPIKE = 8, CUBE = 12, SHIP = 13, BALL = 47, WAVE = 660;
static constexpr int LENGTH = 620;   // about 60 seconds at normal speed
static constexpr int PER_DAY = 3;
static char const* NAMES[7] = {"Easy","Normal","Hard","Harder","Insane","Demon","Extreme Demon"};

class $modify(GenUI, EditorUI) {
    struct Fields { int diff = 0; std::mt19937 rng; CCLabelBMFont* label = nullptr; };

    bool init(LevelEditorLayer* layer) {
        if (!EditorUI::init(layer)) return false;
        auto win = CCDirector::get()->getWinSize();
        auto menu = CCMenu::create();
        menu->setPosition({win.width / 2, win.height - 85});
        auto add = [&](char const* text, float x, SEL_MenuHandler fn) {
            auto spr = ButtonSprite::create(text);
            spr->setScale(.5f);
            auto btn = CCMenuItemSpriteExtra::create(spr, this, fn);
            btn->setPositionX(x);
            menu->addChild(btn);
        };
        add("<", -80, menu_selector(GenUI::onEasier));
        add("AI Layout", 0, menu_selector(GenUI::onGenerate));
        add(">", 80, menu_selector(GenUI::onHarder));
        m_fields->label = CCLabelBMFont::create("", "bigFont.fnt");
        m_fields->label->setScale(.35f);
        m_fields->label->setPositionY(-20);
        menu->addChild(m_fields->label);
        this->addChild(menu, 100);
        change(0);
        return true;
    }

    void change(int d) {
        m_fields->diff = (m_fields->diff + d + 7) % 7;
        m_fields->label->setString(NAMES[m_fields->diff]);
    }
    void onEasier(CCObject*) { change(-1); }
    void onHarder(CCObject*) { change(1); }

    int random(int a, int b) { return std::uniform_int_distribution<int>(a, b)(m_fields->rng); }

    void place(int id, int col, int row, float rotation = 0) {
        auto obj = m_editorLayer->createObject(id, {col * 30 + 15.f, row * 30 + 15.f}, true);
        if (obj && rotation != 0) obj->setRotation(rotation);
    }

    // Cube: spikes and one-block steps with room to land
    int cube(int x, int end) {
        int d = m_fields->diff;
        x += 8;
        while (x < end - 8) {
            if (random(0, 3) == 0 && d < 5) {
                int width = random(2, 4);
                for (int i = 0; i < width; i++) place(BLOCK, x + i, 0);
                x += width;
            } else {
                int most = d < 2 ? 1 : d < 4 ? 2 : 3;
                int count = random(1, most);
                if (count == 3 && d < 6 && random(0, 2)) count = 2;
                for (int i = 0; i < count; i++) place(SPIKE, x + i, 0);
                x += count;
            }
            static int const GAP[7] = {9, 8, 7, 6, 5, 5, 4};
            x += GAP[d] + random(0, 2);
        }
        return end;
    }

    // Ship and wave: a corridor that starts and ends in the middle (row 4)
    int corridor(int x, int end, bool wave, bool fromFloor) {
        int d = m_fields->diff;
        int gap = wave ? (d < 2 ? 6 : d < 4 ? 5 : d < 6 ? 4 : 3)
                       : (d < 2 ? 6 : d < 4 ? 5 : d < 6 ? 4 : 3);
        int center = 4, target = 4, hold = 0;
        int step = wave ? 1 : (d < 3 ? 5 : d < 5 ? 4 : 3);
        for (int c = x; c < end; c++) {
            bool edge = c < x + 6 || c > end - 12;
            if (edge) target = 4;
            else if (center == target && ++hold > (wave ? 1 : 3)) {
                target = random(3, wave ? 6 : 5);
                hold = 0;
            }
            if ((c - x) % step == 0 && center != target) center += target > center ? 1 : -1;
            int size = (c < x + 6 || c > end - 6) ? std::max(gap, 4) : gap;
            int low = center - size / 2;
            int high = low + size;
            if (fromFloor && c < x + 24) low = std::min(low, std::max(0, (c - x - 4) / 4));
            for (int r = 0; r < low; r++) place(BLOCK, c, r);
            for (int r = high; r < 10; r++) place(BLOCK, c, r);
        }
        return end;
    }

    // Ball: spikes take turns on the floor and the ceiling
    int ball(int x, int end) {
        int d = m_fields->diff;
        static int const GAP[7] = {10, 9, 8, 7, 6, 5, 5};
        for (int c = x; c < end; c++) place(BLOCK, c, 7);
        bool floor = true;
        for (int c = x + 10; c < end - 18; c += GAP[d] + random(0, 2)) {
            int count = d > 3 ? random(1, 2) : 1;
            for (int i = 0; i < count; i++) place(SPIKE, c + i, floor ? 0 : 6, floor ? 0.f : 180.f);
            floor = !floor;
        }
        for (int row : {1, 5}) place(10, end - 14, row);   // normal gravity
        return end;
    }

    void onGenerate(CCObject*) {
        if (m_editorLayer->m_objects->count() > 0) {
            FLAlertLayer::create("AI Layout", "Open a NEW empty level first.", "OK")->show();
            return;
        }
        int64_t today = std::time(nullptr) / 86400;
        int64_t used = Mod::get()->getSavedValue<int64_t>("day") == today
            ? Mod::get()->getSavedValue<int64_t>("used") : 0;
        if (used >= PER_DAY) {
            FLAlertLayer::create("AI Layout", "3 of 3 used today. Come back tomorrow.", "OK")->show();
            return;
        }
        m_fields->rng.seed(static_cast<unsigned>(std::time(nullptr)) ^ std::random_device{}());

        int x = 4, mode = 0, previous = 0;                       // 0 cube, 1 ship, 2 ball, 3 wave
        while (x < LENGTH) {
            int end = std::min(x + random(60, 90), LENGTH);
            if (LENGTH - end < 40) end = LENGTH;
            if (mode == 0) x = cube(x, end);
            else if (mode == 2) x = ball(x, end);
            else x = corridor(x, end, mode == 3, previous == 0 || previous == 2);
            if (x >= LENGTH) break;
            int next = (mode + random(1, 3)) % 4;
            int const PORTAL[4] = {CUBE, SHIP, BALL, WAVE};
            place(PORTAL[next], x, mode == 0 || mode == 2 ? 1 : 4);
            previous = mode;
            mode = next;
            x += 1;
        }
        Mod::get()->setSavedValue<int64_t>("day", today);
        Mod::get()->setSavedValue<int64_t>("used", used + 1);
        auto text = fmt::format("Done! {} of 3 left today. Test it in practice mode.", PER_DAY - used - 1);
        FLAlertLayer::create("AI Layout", text.c_str(), "OK")->show();
    }
};
