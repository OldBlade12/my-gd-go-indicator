#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <algorithm>
#include <vector>

using namespace geode::prelude;

struct IndicatorItem {
    float percent = 50.f;
    std::string text = "Go!";
    ccColor3B color = {255, 255, 255};
    float scale = 1.0f;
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
        it.enabled = v["e"].asBool().unwrapOr(true);
        it.color = {
            static_cast<GLubyte>(v["r"].asInt().unwrapOr(255)),
            static_cast<GLubyte>(v["g"].asInt().unwrapOr(255)),
            static_cast<GLubyte>(v["b"].asInt().unwrapOr(255))
        };
        return Ok(it);
    }
    static matjson::Value toJson(IndicatorItem const& it) {
        return matjson::makeObject({
            {"p", it.percent}, {"t", it.text}, {"s", it.scale}, {"e", it.enabled},
            {"r", it.color.r}, {"g", it.color.g}, {"b", it.color.b}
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
    auto box = CCNode::create();
    box->setID("go-ind-box"_spr);
    box->setContentSize(sz);
    box->setPosition({0.f, 0.f});

    for (const auto& it : data.items) {
        if (!it.enabled) continue;
        float x = sz.width * (std::clamp(it.percent, 0.f, 100.f) / 100.f);
        float finalScale = 0.35f * it.scale * data.universalScale;

        auto node = CCNode::create();
        node->setPosition({x, sz.height / 2.f});

        // Вертикальная отметка на полоске
        auto tick = CCLayerColor::create({it.color.r, it.color.g, it.color.b, 220}, 1.5f, sz.height + 2.f);
        tick->ignoreAnchorPointForPosition(false);
        tick->setAnchorPoint({0.5f, 0.5f});
        node->addChild(tick);

        // Тень текста (как в оригинале на втором скриншоте)
        auto shadow = CCLabelBMFont::create(it.text.c_str(), "bigFont.fnt");
        shadow->setScale(finalScale);
        shadow->setColor({0, 0, 0});
        shadow->setOpacity(180);
        shadow->setPosition({0.8f, -0.8f});
        node->addChild(shadow);

        // Основной текст прямо на полоске прогресс-бара
        auto lbl = CCLabelBMFont::create(it.text.c_str(), "bigFont.fnt");
        lbl->setScale(finalScale);
        lbl->setColor(it.color);
        lbl->setPosition({0.f, 0.f});
        node->addChild(lbl);

        box->addChild(node);
    }
    bar->addChild(box, 20);
}

static const std::vector<ccColor3B> COLORS = {
    {255, 255, 255}, {0, 255, 80}, {0, 220, 255}, {255, 220, 0}, {255, 70, 70}, {210, 90, 255}
};
class ProgressIndicatorsPopup : public geode::Popup {
protected:
    GJGameLevel* m_level = nullptr;
    LevelIndicators m_data;
    ScrollLayer* m_scroll = nullptr;
    CCLabelBMFont* m_uScaleLbl = nullptr;

    bool init(GJGameLevel* level) {
        if (!Popup::init(450.f, 265.f)) return false;
        m_level = level;
        m_data = loadLevelData(level);
        this->setTitle("Progress Indicators");

        // Сдвигаем окно немного влево, чтобы справа встала панель Enabled / Add / Universal Scale
        m_mainLayer->setPositionX(m_mainLayer->getPositionX() - 48.f);
        auto win = m_mainLayer->getContentSize();

        // Тёмно-коричневая подложка списка (как на втором скриншоте)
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

        // Правая колонка управления снаружи окна (Enabled, Add, Universal Scale)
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
        m_scroll->m_contentLayer->removeAllChildren();
        float rowH = 54.f;
        float totalH = std::max(205.f, rowH * m_data.items.size());
        m_scroll->m_contentLayer->setContentSize({416.f, totalH});

        for (size_t i = 0; i < m_data.items.size(); ++i) {
            auto& it = m_data.items[i];
            float y = totalH - (i * rowH) - (rowH / 2.f);

            // Синяя карточка строки (как на втором скриншоте)
            auto card = extension::CCScale9Sprite::create("GJ_square02.png");
            card->setContentSize({404.f, 48.f});
            card->setPosition({208.f, y});
            m_scroll->m_contentLayer->addChild(card);

            auto rowMenu = CCMenu::create();
            rowMenu->setPosition({0.f, 0.f});
            card->addChild(rowMenu, 5);

            // 1. Красный крестик удаления слева
            auto delSpr = CCSprite::createWithSpriteFrameName("GJ_deleteIcon_001.png");
            delSpr->setScale(0.75f);
            auto delBtn = CCMenuItemSpriteExtra::create(delSpr, this, menu_selector(ProgressIndicatorsPopup::onDel));
            delBtn->setTag(static_cast<int>(i));
            delBtn->setPosition({20.f, 24.f});
            rowMenu->addChild(delBtn);

            // 2. Иконка кубка + поле процента + ползунок
            auto cup = CCSprite::createWithSpriteFrameName("GJ_achImage_001.png");
            cup->setScale(0.45f);
            cup->setPosition({48.f, 31.f});
            card->addChild(cup);

            auto pctInput = TextInput::create(54.f, "50.00");
            pctInput->setFilter("0123456789.");
            pctInput->setString(fmt::format("{:.2f}", it.percent));
            pctInput->setScale(0.75f);
            pctInput->setPosition({92.f, 32.f});
            pctInput->setCallback([this, i](const std::string& str) {
                if (i < m_data.items.size()) {
                    m_data.items[i].percent = std::clamp(numFromString<float>(str).unwrapOr(50.f), 0.f, 100.f);
                    sync();
                }
            });
            card->addChild(pctInput);

            auto slider = Slider::create(this, menu_selector(ProgressIndicatorsPopup::onSlider), 0.45f);
            slider->setTag(static_cast<int>(i));
            slider->setValue(std::clamp(it.percent, 0.f, 100.f) / 100.f);
            slider->setPosition({82.f, 12.f});
            card->addChild(slider);

            // 3. Галочка активности метки
            auto itemToggle = CCMenuItemToggler::createWithStandardSprites(this, menu_selector(ProgressIndicatorsPopup::onItemToggle), 0.65f);
            itemToggle->setTag(static_cast<int>(i));
            itemToggle->toggle(it.enabled);
            itemToggle->setPosition({155.f, 24.f});
            rowMenu->addChild(itemToggle);

            // 4. Поле ввода текста метки ("Go!")
            auto txtInput = TextInput::create(105.f, "Go!");
            txtInput->setString(it.text);
            txtInput->setScale(0.8f);
            txtInput->setPosition({228.f, 24.f});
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
            scTitle->setPosition({312.f, 33.f});
            card->addChild(scTitle);

            auto scVal = CCLabelBMFont::create(fmt::format("{:.2f}", it.scale).c_str(), "bigFont.fnt");
            scVal->setScale(0.32f);
            scVal->setPosition({312.f, 15.f});
            card->addChild(scVal);

            auto scMinus = CCMenuItemSpriteExtra::create(CCLabelBMFont::create("-", "bigFont.fnt"), this, menu_selector(ProgressIndicatorsPopup::onItemScaleDown));
            scMinus->setScale(0.45f);
            scMinus->setTag(static_cast<int>(i));
            scMinus->setPosition({288.f, 15.f});
            rowMenu->addChild(scMinus);

            auto scPlus = CCMenuItemSpriteExtra::create(CCLabelBMFont::create("+", "bigFont.fnt"), this, menu_selector(ProgressIndicatorsPopup::onItemScaleUp));
            scPlus->setScale(0.45f);
            scPlus->setTag(static_cast<int>(i));
            scPlus->setPosition({336.f, 15.f});
            rowMenu->addChild(scPlus);

            // 6. Квадрат выбора цвета справа
            auto colBg = CCLayerColor::create({it.color.r, it.color.g, it.color.b, 255}, 22.f, 22.f);
            colBg->ignoreAnchorPointForPosition(false);
            colBg->setAnchorPoint({0.5f, 0.5f});
            auto colBtn = CCMenuItemSpriteExtra::create(colBg, this, menu_selector(ProgressIndicatorsPopup::onColor));
            colBtn->setTag(static_cast<int>(i));
            colBtn->setPosition({378.f, 24.f});
            rowMenu->addChild(colBtn);
        }
        m_scroll->moveToTop();
    }

    void onGlobalToggle(CCObject* sender) {
        m_data.globalEnabled = !static_cast<CCMenuItemToggler*>(sender)->isToggled();
        sync();
    }

    void onAdd(CCObject*) {
        m_data.items.push_back(IndicatorItem{50.f, "Go!", {255, 255, 255}, 1.0f, true});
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
        auto slider = static_cast<Slider*>(thumb->getParent()->getParent());
        int idx = slider->getTag();
        if (idx >= 0 && idx < static_cast<int>(m_data.items.size())) {
            m_data.items[idx].percent = std::round(thumb->getValue() * 1000.f) / 10.f;
            sync();
            rebuildList();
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
            m_data.items[idx].scale = std::min(5.0f, m_data.items[idx].scale + 0.1f);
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
        m_data.universalScale = std::min(5.0f, m_data.universalScale + 0.1f);
        m_uScaleLbl->setString(fmt::format("{:.2f}", m_data.universalScale).c_str());
        sync();
    }

    void onColor(CCObject* sender) {
        int idx = sender->getTag();
        if (idx >= 0 && idx < static_cast<int>(m_data.items.size())) {
            auto cur = m_data.items[idx].color;
            size_t next = 0;
            for (size_t c = 0; c < COLORS.size(); ++c) {
                if (COLORS[c].r == cur.r && COLORS[c].g == cur.g && COLORS[c].b == cur.b) {
                    next = (c + 1) % COLORS.size();
                    break;
                }
            }
            m_data.items[idx].color = COLORS[next];
            sync();
            rebuildList();
        }
    }

public:
    static ProgressIndicatorsPopup* create(GJGameLevel* lvl) {
        auto ret = new ProgressIndicatorsPopup();
        if (ret && ret->init(lvl)) {
            ret->autorelease();
            return ret;
        }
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
    void setupHasCompleted() {
        PlayLayer::setupHasCompleted();
        refreshProgressBarIndicators(this);
    }
    void resetLevel() {
        PlayLayer::resetLevel();
        refreshProgressBarIndicators(this);
    }
};

class $modify(IndicatorPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        auto spr = CircleButtonSprite::createWithSpriteFrameName("GJ_infoIcon_001.png", 0.85f, CircleBaseColor::Green, CircleBaseSize::Small);
        if (auto icon = spr->getChildByType<CCSprite>(0)) icon->setVisible(false);
        auto pct = CCLabelBMFont::create("%", "bigFont.fnt");
        pct->setScale(0.55f);
        pct->setPosition(spr->getContentSize() / 2.f);
        spr->addChild(pct, 5);

        auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(IndicatorPauseLayer::onOpen));
        if (auto rightMenu = this->getChildByID("right-button-menu")) {
            rightMenu->addChild(btn);
            rightMenu->updateLayout();
        } else {
            auto win = CCDirector::sharedDirector()->getWinSize();
            auto menu = CCMenu::create();
            menu->setPosition({win.width - 36.f, win.height / 2.f - 40.f});
            btn->setPosition({0.f, 0.f});
            menu->addChild(btn);
            this->addChild(menu, 10);
        }
    }
    void onOpen(CCObject*) {
        if (auto pl = PlayLayer::get()) ProgressIndicatorsPopup::create(pl->m_level)->show();
    }
};
