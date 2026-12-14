#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <algorithm>
#include <vector>
#include <cmath>

using namespace geode::prelude;

struct IndicatorItem {
    float percent = 50.f;
    std::string text = "Go!";
    float scale = 1.0f;
    int fontIdx = 0;
    bool enabled = true;
};

struct LevelIndicators {
    bool globalEnabled = true;
    float universalScale = 1.0f;
    std::vector<IndicatorItem> items;
};

template <>
struct matjson::Serialize<IndicatorItem> {
    static Result<IndicatorItem> fromJson(matjson::Value const& v) {
        IndicatorItem it;
        it.percent = static_cast<float>(v["p"].asDouble().unwrapOr(50.0));
        it.text = v["t"].asString().unwrapOr("Go!");
        it.scale = static_cast<float>(v["s"].asDouble().unwrapOr(1.0));
        it.fontIdx = static_cast<int>(v["f"].asInt().unwrapOr(0));
        it.enabled = v["e"].asBool().unwrapOr(true);
        return Ok(it);
    }
    static matjson::Value toJson(IndicatorItem const& it) {
        return matjson::makeObject({
            {"p", it.percent}, {"t", it.text}, {"s", it.scale}, {"f", it.fontIdx}, {"e", it.enabled}
        });
    }
};

template <>
struct matjson::Serialize<LevelIndicators> {
    static Result<LevelIndicators> fromJson(matjson::Value const& v) {
        LevelIndicators data;
        data.globalEnabled = v["en"].asBool().unwrapOr(true);
        data.universalScale = static_cast<float>(v["us"].asDouble().unwrapOr(1.0));
        data.items = v["items"].as<std::vector<IndicatorItem>>().unwrapOr(std::vector<IndicatorItem>{});
        return Ok(data);
    }
    static matjson::Value toJson(LevelIndicators const& d) {
        return matjson::makeObject({
            {"en", d.globalEnabled}, {"us", d.universalScale}, {"items", d.items}
        });
    }
};

static const std::vector<const char*> FONTS = {
    "bigFont.fnt", "goldFont.fnt", "chatFont.fnt"
};

std::string getLevelKey(GJGameLevel* lvl) {
    if (!lvl) return "unknown";
    return lvl->m_levelID > 0 ? fmt::format("lvl_{}", lvl->m_levelID.value()) : fmt::format("loc_{}", lvl->m_levelName);
}

LevelIndicators loadLevelData(GJGameLevel* lvl) {
    return Mod::get()->getSavedValue<LevelIndicators>(getLevelKey(lvl), LevelIndicators{});
}

void saveLevelData(GJGameLevel* lvl, const LevelIndicators& data) {
    Mod::get()->setSavedValue(getLevelKey(lvl), data);
}

CCNode* findProgressBar(PlayLayer* pl) {
    if (!pl) return nullptr;
    if (pl->m_progressBar) return pl->m_progressBar;
    CCSize win = CCDirector::sharedDirector()->getWinSize();
    for (CCNode* n : pl->getChildrenExt()) {
        CCSize sz = n->getContentSize();
        if (sz.width > 200.f && sz.height > 4.f && sz.height < 25.f && n->getPositionY() > win.height * 0.8f) return n;
    }
    return nullptr;
}

void refreshProgressBarIndicators(PlayLayer* pl) {
    auto bar = findProgressBar(pl);
    if (!bar) return;
    if (auto old = bar->getChildByID("go-ind-box"_spr)) old->removeFromParent();

    auto data = loadLevelData(pl->m_level);
    if (!data.globalEnabled || data.items.empty()) return;

    CCSize sz = bar->getContentSize();
    float innerW = std::max(10.f, sz.width - 4.f);
    float innerH = std::max(4.f, sz.height - 4.f);

    auto box = CCNode::create();
    box->setID("go-ind-box"_spr);
    box->setContentSize(sz);
    box->setPosition({0.f, 0.f});

    for (const auto& it : data.items) {
        if (!it.enabled) continue;
        float pct = std::clamp(it.percent, 0.f, 100.f) / 100.f;
        float x = 2.f + innerW * pct;

        const char* fontName = FONTS[std::clamp(it.fontIdx, 0, static_cast<int>(FONTS.size()) - 1)];
        float baseScale = (it.fontIdx == 2) ? 0.55f : 0.32f;
        float finalScale = std::clamp(baseScale * it.scale * data.universalScale, 0.08f, 2.0f);

        auto node = CCNode::create();
        node->setPosition({x, sz.height / 2.f});

        // Чёрная обводка и белая риска строго внутри высоты прогресс-бара
        auto tickBorder = CCLayerColor::create({0, 0, 0, 210}, 2.5f, innerH);
        tickBorder->ignoreAnchorPointForPosition(false);
        tickBorder->setAnchorPoint({0.5f, 0.5f});
        node->addChild(tickBorder, 1);

        auto tick = CCLayerColor::create({255, 255, 255, 245}, 1.2f, innerH);
        tick->ignoreAnchorPointForPosition(false);
        tick->setAnchorPoint({0.5f, 0.5f});
        node->addChild(tick, 2);

        std::string safeText = it.text.substr(0, 24);
        float textY = -(sz.height / 2.f + 7.f * finalScale + 4.f);

        auto shadow = CCLabelBMFont::create(safeText.c_str(), fontName);
        shadow->setScale(finalScale);
        shadow->setColor({0, 0, 0});
        shadow->setOpacity(190);
        shadow->setPosition({0.7f, textY - 0.7f});
        node->addChild(shadow, 3);

        auto lbl = CCLabelBMFont::create(safeText.c_str(), fontName);
        lbl->setScale(finalScale);
        lbl->setColor({255, 255, 255});
        lbl->setPosition({0.f, textY});
        node->addChild(lbl, 4);

        box->addChild(node);
    }
    bar->addChild(box, 20);
}

class ProgressIndicatorsPopup : public geode::Popup {
protected:
    GJGameLevel* m_level = nullptr;
    LevelIndicators m_data;
    ScrollLayer* m_scroll = nullptr;
    CCLabelBMFont* m_uScaleLbl = nullptr;
    std::vector<TextInput*> m_pctInputs;
    std::vector<Slider*> m_sliders;
    bool m_updatingUI = false;

    bool init(GJGameLevel* level) {
        if (!Popup::init(450.f, 265.f)) return false;
        m_level = level;
        m_data = loadLevelData(level);
        this->setTitle("Progress Indicators");

        m_mainLayer->setPositionX(m_mainLayer->getPositionX() - 48.f);
        auto win = m_mainLayer->getContentSize();

        auto listBg = CCLayerColor::create({65, 35, 15, 255}, 416.f, 205.f);
        listBg->ignoreAnchorPointForPosition(false);
        listBg->setAnchorPoint({0.5f, 0.5f});
        listBg->setPosition({win.width / 2.f, win.height / 2.f - 14.f});
        m_mainLayer->addChild(listBg);

        m_scroll = ScrollLayer::create({416.f, 205.f});
        m_scroll->ignoreAnchorPointForPosition(false);
        m_scroll->setAnchorPoint({0.5f, 0.5f});
        m_scroll->setPosition({win.width / 2.f, win.height / 2.f - 14.f});
        m_mainLayer->addChild(m_scroll, 2);

        float rightX = win.width + 52.f;

        auto enToggle = CCMenuItemToggler::createWithStandardSprites(this, menu_selector(ProgressIndicatorsPopup::onGlobalToggle), 0.8f);
        enToggle->toggle(m_data.globalEnabled);
        enToggle->setPosition({rightX - 32.f, win.height - 25.f});
        m_buttonMenu->addChild(enToggle);

        auto enLbl = CCLabelBMFont::create("Enabled", "goldFont.fnt");
        enLbl->setScale(0.55f);
        enLbl->setAnchorPoint({0.f, 0.5f});
        enLbl->setPosition({rightX - 14.f, win.height - 25.f});
        m_mainLayer->addChild(enLbl);

        auto addSpr = ButtonSprite::create("Add", "goldFont.fnt", "GJ_button_01.png", 0.85f);
        auto addBtn = CCMenuItemSpriteExtra::create(addSpr, this, menu_selector(ProgressIndicatorsPopup::onAdd));
        addBtn->setPosition({rightX + 8.f, win.height - 62.f});
        m_buttonMenu->addChild(addBtn);

        auto uTitle = CCLabelBMFont::create("Universal\nScale", "goldFont.fnt", 100.f, kCCTextAlignmentCenter);
        uTitle->setScale(0.55f);
        uTitle->setPosition({rightX + 8.f, win.height - 102.f});
        m_mainLayer->addChild(uTitle);

        m_uScaleLbl = CCLabelBMFont::create(fmt::format("{:.2f}", m_data.universalScale).c_str(), "bigFont.fnt");
        m_uScaleLbl->setScale(0.45f);
        m_uScaleLbl->setPosition({rightX + 8.f, win.height - 132.f});
        m_mainLayer->addChild(m_uScaleLbl);

        auto uMinus = CCMenuItemSpriteExtra::create(ButtonSprite::create("-", "bigFont.fnt", "GJ_button_04.png", 0.5f), this, menu_selector(ProgressIndicatorsPopup::onUScaleDown));
        uMinus->setPosition({rightX - 24.f, win.height - 132.f});
        m_buttonMenu->addChild(uMinus);

        auto uPlus = CCMenuItemSpriteExtra::create(ButtonSprite::create("+", "bigFont.fnt", "GJ_button_04.png", 0.5f), this, menu_selector(ProgressIndicatorsPopup::onUScaleUp));
        uPlus->setPosition({rightX + 40.f, win.height - 132.f});
        m_buttonMenu->addChild(uPlus);

        rebuildList();
        return true;
    }

    void sync() {
        saveLevelData(m_level, m_data);
        if (auto pl = PlayLayer::get()) refreshProgressBarIndicators(pl);
    }

    void rebuildList() {
        m_pctInputs.clear();
        m_sliders.clear();
        m_scroll->m_contentLayer->removeAllChildren();

        float rowH = 54.f;
        float totalH = std::max(205.f, rowH * m_data.items.size());
        m_scroll->m_contentLayer->setContentSize({416.f, totalH});

        for (size_t i = 0; i < m_data.items.size(); ++i) {
            auto& it = m_data.items[i];
            float y = totalH - (i * rowH) - (rowH / 2.f);

            auto card = extension::CCScale9Sprite::create("GJ_square02.png");
            card->setContentSize({404.f, 48.f});
            card->setPosition({208.f, y});
            m_scroll->m_contentLayer->addChild(card);

            auto rowMenu = CCMenu::create();
            rowMenu->setPosition({0.f, 0.f});
            card->addChild(rowMenu, 5);

            // 1. Красный крестик слева
            auto delSpr = CCSprite::createWithSpriteFrameName("GJ_deleteIcon_001.png");
            delSpr->setScale(0.75f);
            auto delBtn = CCMenuItemSpriteExtra::create(delSpr, this, menu_selector(ProgressIndicatorsPopup::onDel));
            delBtn->setTag(static_cast<int>(i));
            delBtn->setPosition({20.f, 24.f});
            rowMenu->addChild(delBtn);

            // 2. Кубок + процент + ползунок
            auto cup = CCSprite::createWithSpriteFrameName("GJ_achImage_001.png");
            cup->setScale(0.45f);
            cup->setPosition({48.f, 32.f});
            card->addChild(cup);

            auto pctInput = TextInput::create(56.f, "50.00");
            pctInput->setFilter("0123456789.");
            pctInput->setMaxCharCount(6);
            pctInput->setString(fmt::format("{:.2f}", it.percent));
            pctInput->setScale(0.75f);
            pctInput->setPosition({92.f, 32.f});
            pctInput->setCallback([this, i](const std::string& str) {
                if (m_updatingUI || i >= m_data.items.size()) return;
                float val = std::clamp(numFromString<float>(str).unwrapOr(50.f), 0.f, 100.f);
                m_data.items[i].percent = val;
                if (i < m_sliders.size() && m_sliders[i]) {
                    m_sliders[i]->setValue(val / 100.f);
                }
                sync();
            });
            card->addChild(pctInput);
            m_pctInputs.push_back(pctInput);

            auto slider = Slider::create(this, menu_selector(ProgressIndicatorsPopup::onSlider), 0.45f);
            slider->setTag(static_cast<int>(i));
            slider->setValue(std::clamp(it.percent, 0.f, 100.f) / 100.f);
            slider->setPosition({82.f, 12.f});
            card->addChild(slider);
            m_sliders.push_back(slider);

            // 3. Галочка активности метки
            auto itemToggle = CCMenuItemToggler::createWithStandardSprites(this, menu_selector(ProgressIndicatorsPopup::onItemToggle), 0.65f);
            itemToggle->setTag(static_cast<int>(i));
            itemToggle->toggle(it.enabled);
            itemToggle->setPosition({155.f, 24.f});
            rowMenu->addChild(itemToggle);

            // 4. Широкое поле ввода текста ("Go!")
            auto txtInput = TextInput::create(135.f, "Go!");
            txtInput->setMaxCharCount(24);
            txtInput->setString(it.text);
            txtInput->setScale(0.82f);
            txtInput->setPosition({242.f, 24.f});
            txtInput->setCallback([this, i](const std::string& str) {
                if (i < m_data.items.size()) {
                    m_data.items[i].text = str.empty() ? "Go!" : str;
                    sync();
                }
            });
            card->addChild(txtInput);

            // 5. Настройка Scale метки
            auto scTitle = CCLabelBMFont::create("Scale", "goldFont.fnt");
            scTitle->setScale(0.45f);
            scTitle->setPosition({338.f, 33.f});
            card->addChild(scTitle);

            auto scVal = CCLabelBMFont::create(fmt::format("{:.2f}", it.scale).c_str(), "bigFont.fnt");
            scVal->setScale(0.32f);
            scVal->setPosition({338.f, 15.f});
            card->addChild(scVal);

            auto scMinus = CCMenuItemSpriteExtra::create(CCLabelBMFont::create("-", "bigFont.fnt"), this, menu_selector(ProgressIndicatorsPopup::onItemScaleDown));
            scMinus->setScale(0.45f);
            scMinus->setTag(static_cast<int>(i));
            scMinus->setPosition({314.f, 15.f});
            rowMenu->addChild(scMinus);

            auto scPlus = CCMenuItemSpriteExtra::create(CCLabelBMFont::create("+", "bigFont.fnt"), this, menu_selector(ProgressIndicatorsPopup::onItemScaleUp));
            scPlus->setScale(0.45f);
            scPlus->setTag(static_cast<int>(i));
            scPlus->setPosition({362.f, 15.f});
            rowMenu->addChild(scPlus);

            // 6. Кнопка выбора шрифта "A" справа
            auto fontSpr = ButtonSprite::create("A", "bigFont.fnt", "GJ_button_04.png", 0.55f);
            auto fontBtn = CCMenuItemSpriteExtra::create(fontSpr, this, menu_selector(ProgressIndicatorsPopup::onFont));
            fontBtn->setTag(static_cast<int>(i));
            fontBtn->setPosition({386.f, 24.f});
            rowMenu->addChild(fontBtn);
        }
        m_scroll->moveToTop();
    }

    void onGlobalToggle(CCObject* sender) {
        m_data.globalEnabled = !static_cast<CCMenuItemToggler*>(sender)->isToggled();
        sync();
    }

    void onAdd(CCObject*) {
        m_data.items.push_back(IndicatorItem{50.f, "Go!", 1.0f, 0, true});
        sync();
        rebuildList();
    }

    void onDel(CCObject* sender) {
        int idx = sender->getTag();
        if (idx >= 0 && idx < static_cast<int>(m_data.items.size())) {
            m_data.items.erase(m_data.items.begin() + idx);
            sync();
            rebuildList();
        }
    }

    void onSlider(CCObject* sender) {
        auto thumb = static_cast<SliderThumb*>(sender);
        if (!thumb || !thumb->getParent() || !thumb->getParent()->getParent()) return;
        auto slider = static_cast<Slider*>(thumb->getParent()->getParent());
        int idx = slider->getTag();
        if (idx >= 0 && idx < static_cast<int>(m_data.items.size())) {
            float val = std::clamp(std::round(thumb->getValue() * 1000.f) / 10.f, 0.f, 100.f);
            m_data.items[idx].percent = val;
            if (idx < static_cast<int>(m_pctInputs.size()) && m_pctInputs[idx]) {
                m_updatingUI = true;
                m_pctInputs[idx]->setString(fmt::format("{:.2f}", val));
                m_updatingUI = false;
            }
            sync();
        }
    }

    void onItemToggle(CCObject* sender) {
        auto tog = static_cast<CCMenuItemToggler*>(sender);
        int idx = tog->getTag();
        if (idx >= 0 && idx < static_cast<int>(m_data.items.size())) {
            m_data.items[idx].enabled = !tog->isToggled();
            sync();
        }
    }

    void onItemScaleDown(CCObject* sender) {
        int idx = sender->getTag();
        if (idx >= 0 && idx < static_cast<int>(m_data.items.size())) {
            m_data.items[idx].scale = std::max(0.2f, m_data.items[idx].scale - 0.1f);
            sync();
            rebuildList();
        }
    }

    void onItemScaleUp(CCObject* sender) {
        int idx = sender->getTag();
        if (idx >= 0 && idx < static_cast<int>(m_data.items.size())) {
            m_data.items[idx].scale = std::min(3.0f, m_data.items[idx].scale + 0.1f);
            sync();
            rebuildList();
        }
    }

    void onUScaleDown(CCObject*) {
        m_data.universalScale = std::max(0.2f, m_data.universalScale - 0.1f);
        m_uScaleLbl->setString(fmt::format("{:.2f}", m_data.universalScale).c_str());
        sync();
    }

    void onUScaleUp(CCObject*) {
        m_data.universalScale = std::min(3.0f, m_data.universalScale + 0.1f);
        m_uScaleLbl->setString(fmt::format("{:.2f}", m_data.universalScale).c_str());
        sync();
    }

    void onFont(CCObject* sender) {
        int idx = sender->getTag();
        if (idx >= 0 && idx < static_cast<int>(m_data.items.size())) {
            m_data.items[idx].fontIdx = (m_data.items[idx].fontIdx + 1) % static_cast<int>(FONTS.size());
            sync();
            rebuildList();
        }
    }

public:
    static ProgressIndicatorsPopup* create(GJGameLevel* lvl) {
        auto ret = new ProgressIndicatorsPopup();
        if (ret && ret->init(lvl)) { ret->autorelease(); return ret; }
        delete ret;
        return nullptr;
    }
};

class $modify(IndicatorPlayLayer, PlayLayer) {
    bool init(GJGameLevel* lvl, bool dontCreate) {
        if (!PlayLayer::init(lvl, dontCreate)) return false;
        refreshProgressBarIndicators(this);
        return true;
    }
    void setupHasCompleted() { PlayLayer::setupHasCompleted(); refreshProgressBarIndicators(this); }
    void resetLevel() { PlayLayer::resetLevel(); refreshProgressBarIndicators(this); }
};

class $modify(IndicatorPauseLayer, PauseLayer) {
    struct Fields {
        CCMenu* m_fallbackMenu = nullptr;
    };

    void customSetup() {
        PauseLayer::customSetup();
        auto spr = CircleButtonSprite::createWithSpriteFrameName("GJ_infoIcon_001.png", 0.85f, CircleBaseColor::Green, CircleBaseSize::Small);
        if (auto icon = spr->getChildByType<CCSprite>(0)) icon->setVisible(false);
        auto pct = CCLabelBMFont::create("%", "bigFont.fnt");
        pct->setScale(0.55f);
        pct->setPosition(spr->getContentSize() / 2.f);
        spr->addChild(pct, 5);

        auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(IndicatorPauseLayer::onOpen));
        btn->setID("go-indicator-btn"_spr);

        if (auto rightMenu = this->getChildByID("right-button-menu")) {
            rightMenu->addChild(btn);
            rightMenu->updateLayout();
        } else {
            auto win = CCDirector::sharedDirector()->getWinSize();
            auto menu = CCMenu::create();
            menu->setID("go-indicator-fallback-menu"_spr);
            menu->setPosition({win.width - 36.f, win.height / 2.f - 40.f});
            btn->setPosition({0.f, 0.f});
            menu->addChild(btn);
            this->addChild(menu, 10);
            m_fields->m_fallbackMenu = menu;
        }
    }

    void onHide(CCObject* sender) {
        PauseLayer::onHide(sender);
        if (m_fields->m_fallbackMenu) {
            m_fields->m_fallbackMenu->setVisible(!m_fields->m_fallbackMenu->isVisible());
        }
    }

    void onOpen(CCObject*) {
        if (auto pl = PlayLayer::get()) ProgressIndicatorsPopup::create(pl->m_level)->show();
    }
};
