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
    ccColor3B color = {0, 255, 80};
    bool below = false;
};

template <>
struct matjson::Serialize<IndicatorItem> {
    static Result<IndicatorItem> fromJson(matjson::Value const& value) {
        IndicatorItem item;
        item.percent = value["percent"].asDouble().unwrapOr(50.0);
        item.text = value["text"].asString().unwrapOr("Go!");
        item.below = value["below"].asBool().unwrapOr(false);
        auto r = static_cast<GLubyte>(value["r"].asInt().unwrapOr(0));
        auto g = static_cast<GLubyte>(value["g"].asInt().unwrapOr(255));
        auto b = static_cast<GLubyte>(value["b"].asInt().unwrapOr(80));
        item.color = {r, g, b};
        return Ok(item);
    }

    static matjson::Value toJson(IndicatorItem const& item) {
        return matjson::makeObject({
            {"percent", item.percent},
            {"text", item.text},
            {"below", item.below},
            {"r", item.color.r},
            {"g", item.color.g},
            {"b", item.color.b}
        });
    }
};

std::string getLevelKey(GJGameLevel* level) {
    if (!level) return "unknown";
    if (level->m_levelID > 0) {
        return fmt::format("lvl_{}", level->m_levelID.value());
    }
    return fmt::format("local_{}", level->m_levelName);
}

std::vector<IndicatorItem> loadIndicators(GJGameLevel* level) {
    return Mod::get()->getSavedValue<std::vector<IndicatorItem>>(getLevelKey(level), {});
}

void saveIndicators(GJGameLevel* level, const std::vector<IndicatorItem>& items) {
    Mod::get()->setSavedValue(getLevelKey(level), items);
}

CCNode* findProgressBar(PlayLayer* playLayer) {
    if (!playLayer) return nullptr;
    if (playLayer->m_progressBar) return playLayer->m_progressBar;

    CCSize winSize = CCDirector::sharedDirector()->getWinSize();
    CCObject* obj = nullptr;
    CCARRAY_FOREACH(playLayer->getChildren(), obj) {
        if (auto node = typeinfo_cast<CCNode*>(obj)) {
            CCSize sz = node->getContentSize();
            if (sz.width > 200.f && sz.height > 4.f && sz.height < 25.f && node->getPositionY() > winSize.height * 0.8f) {
                return node;
            }
        }
    }
    return nullptr;
}

void refreshProgressBarIndicators(PlayLayer* playLayer) {
    auto bar = findProgressBar(playLayer);
    if (!bar) return;

    if (auto oldContainer = bar->getChildByID("go-indicators-container"_spr)) {
        oldContainer->removeFromParent();
    }

    auto items = loadIndicators(playLayer->m_level);
    if (items.empty()) return;

    CCSize barSize = bar->getContentSize();
    auto container = CCNode::create();
    container->setID("go-indicators-container"_spr);
    container->setContentSize(barSize);
    container->setPosition({0.f, 0.f});

    for (const auto& item : items) {
        float pct = std::clamp(item.percent, 0.f, 100.f) / 100.f;
        float xPos = barSize.width * pct;

        auto node = CCNode::create();
        node->setPosition({xPos, barSize.height / 2.f});

        auto tick = CCLayerColor::create(
            {item.color.r, item.color.g, item.color.b, 255},
            2.f,
            barSize.height + 6.f
        );
        tick->ignoreAnchorPointForPosition(false);
        tick->setAnchorPoint({0.5f, 0.5f});
        tick->setPosition({0.f, 0.f});
        node->addChild(tick);

        auto label = CCLabelBMFont::create(item.text.c_str(), "bigFont.fnt");
        label->setScale(0.32f);
        label->setColor(item.color);
        float yOffset = item.below ? -(barSize.height / 2.f + 11.f) : (barSize.height / 2.f + 11.f);
        label->setPosition({0.f, yOffset});
        node->addChild(label);

        container->addChild(node);
    }

    bar->addChild(container, 15);
}
static const std::vector<ccColor3B> PRESET_COLORS = {
    {0, 255, 80},
    {0, 220, 255},
    {255, 220, 0},
    {255, 70, 70},
    {210, 90, 255},
    {255, 255, 255}
};
class GoIndicatorListPopup : public geode::Popup {
protected:
    GJGameLevel* m_level = nullptr;
    std::vector<IndicatorItem> m_items;
    ScrollLayer* m_scroll = nullptr;
    TextInput* m_pctInput = nullptr;
    TextInput* m_txtInput = nullptr;
    CCMenuItemToggler* m_belowToggle = nullptr;
    CCSprite* m_colorPreview = nullptr;
    size_t m_colorIndex = 0;

    bool init(GJGameLevel* level) {
        if (!Popup::init(360.f, 250.f)) return false;

        m_level = level;
        m_items = loadIndicators(level);
        this->setTitle("Go! Indicator");

        auto winSize = m_mainLayer->getContentSize();

        auto listBg = CCLayerColor::create({0, 0, 0, 90}, 320.f, 125.f);
        listBg->ignoreAnchorPointForPosition(false);
        listBg->setAnchorPoint({0.5f, 0.5f});
        listBg->setPosition({winSize.width / 2.f, winSize.height - 102.f});
        m_mainLayer->addChild(listBg);

        m_scroll = ScrollLayer::create({320.f, 125.f});
        m_scroll->setPosition({winSize.width / 2.f - 160.f, winSize.height - 164.5f});
        m_mainLayer->addChild(m_scroll, 2);

        m_pctInput = TextInput::create(58.f, "50%");
        m_pctInput->setFilter("0123456789.");
        m_pctInput->setString("50");
        m_pctInput->setPosition({52.f, 56.f});
        m_mainLayer->addChild(m_pctInput);

        m_txtInput = TextInput::create(95.f, "Go!");
        m_txtInput->setString("Go!");
        m_txtInput->setPosition({135.f, 56.f});
        m_mainLayer->addChild(m_txtInput);

        m_colorPreview = CCSprite::createWithSpriteFrameName("GJ_colorBtn_001.png");
        m_colorPreview->setScale(0.65f);
        m_colorPreview->setColor(PRESET_COLORS[0]);
        auto colorBtn = CCMenuItemSpriteExtra::create(
            m_colorPreview, this, menu_selector(GoIndicatorListPopup::onCycleColor)
        );
        colorBtn->setPosition({203.f, 56.f});
        m_buttonMenu->addChild(colorBtn);

        m_belowToggle = CCMenuItemToggler::createWithStandardSprites(this, nullptr, 0.55f);
        m_belowToggle->setPosition({238.f, 56.f});
        m_buttonMenu->addChild(m_belowToggle);

        auto belowLbl = CCLabelBMFont::create("Снизу", "bigFont.fnt");
        belowLbl->setScale(0.28f);
        belowLbl->setPosition({238.f, 38.f});
        m_mainLayer->addChild(belowLbl);

        auto addSpr = ButtonSprite::create("Добавить", "goldFont.fnt", "GJ_button_01.png", 0.65f);
        auto addBtn = CCMenuItemSpriteExtra::create(
            addSpr, this, menu_selector(GoIndicatorListPopup::onAddItem)
        );
        addBtn->setPosition({302.f, 56.f});
        m_buttonMenu->addChild(addBtn);

        rebuildList();
        return true;
    }

    void rebuildList() {
        m_scroll->m_contentLayer->removeAllChildren();

        float rowHeight = 28.f;
        float totalHeight = std::max(125.f, rowHeight * m_items.size());
        m_scroll->m_contentLayer->setContentSize({320.f, totalHeight});

        if (m_items.empty()) {
            auto emptyLbl = CCLabelBMFont::create("Меток пока нет — добавь первую ниже", "goldFont.fnt");
            emptyLbl->setScale(0.38f);
            emptyLbl->setOpacity(170);
            emptyLbl->setPosition({160.f, 62.5f});
            m_scroll->m_contentLayer->addChild(emptyLbl);
        } else {
            for (size_t i = 0; i < m_items.size(); ++i) {
                const auto& item = m_items[i];
                float yPos = totalHeight - (i * rowHeight) - (rowHeight / 2.f);

                auto row = CCNode::create();
                row->setPosition({0.f, yPos});

                auto info = CCLabelBMFont::create(
                    fmt::format("{:.1f}%  —  \"{}\" ({})", item.percent, item.text, item.below ? "снизу" : "сверху").c_str(),
                    "bigFont.fnt"
                );
                info->setScale(0.35f);
                info->setColor(item.color);
                info->setAnchorPoint({0.f, 0.5f});
                info->setPosition({12.f, 0.f});
                row->addChild(info);

                auto menu = CCMenu::create();
                menu->setPosition({0.f, 0.f});

                auto delSpr = CCSprite::createWithSpriteFrameName("GJ_trashBtn_001.png");
                delSpr->setScale(0.55f);
                auto delBtn = CCMenuItemSpriteExtra::create(
                    delSpr, this, menu_selector(GoIndicatorListPopup::onDeleteItem)
                );
                delBtn->setTag(static_cast<int>(i));
                delBtn->setPosition({300.f, 0.f});
                menu->addChild(delBtn);

                row->addChild(menu);
                m_scroll->m_contentLayer->addChild(row);
            }
        }
        m_scroll->moveToTop();
    }

    void onCycleColor(CCObject*) {
        m_colorIndex = (m_colorIndex + 1) % PRESET_COLORS.size();
        m_colorPreview->setColor(PRESET_COLORS[m_colorIndex]);
    }

    void onAddItem(CCObject*) {
        float pct = 50.f;
        if (auto res = numFromString<float>(m_pctInput->getString())) {
            pct = std::clamp(res.unwrap(), 0.f, 100.f);
        }
        std::string txt = m_txtInput->getString();
        if (txt.empty()) txt = "Go!";

        IndicatorItem item{pct, txt, PRESET_COLORS[m_colorIndex], m_belowToggle->isToggled()};
        m_items.push_back(item);
        std::sort(m_items.begin(), m_items.end(), [](const IndicatorItem& a, const IndicatorItem& b) {
            return a.percent < b.percent;
        });

        saveIndicators(m_level, m_items);
        if (auto playLayer = PlayLayer::get()) refreshProgressBarIndicators(playLayer);
        rebuildList();
    }

    void onDeleteItem(CCObject* sender) {
        int idx = sender->getTag();
        if (idx >= 0 && idx < static_cast<int>(m_items.size())) {
            m_items.erase(m_items.begin() + idx);
            saveIndicators(m_level, m_items);
            if (auto playLayer = PlayLayer::get()) refreshProgressBarIndicators(playLayer);
            rebuildList();
        }
    }

public:
    static GoIndicatorListPopup* create(GJGameLevel* level) {
        auto ret = new GoIndicatorListPopup();
        if (ret && ret->init(level)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

class $modify(IndicatorPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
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

        auto spr = CircleButtonSprite::createWithSpriteFrameName(
            "GJ_infoIcon_001.png", 0.85f, CircleBaseColor::Green, CircleBaseSize::Small
        );
        if (auto icon = spr->getChildByType<CCSprite>(0)) icon->setVisible(false);

        auto pctText = CCLabelBMFont::create("%", "bigFont.fnt");
        pctText->setScale(0.55f);
        pctText->setPosition(spr->getContentSize() / 2.f);
        spr->addChild(pctText, 5);

        auto btn = CCMenuItemSpriteExtra::create(
            spr, this, menu_selector(IndicatorPauseLayer::onOpenIndicators)
        );
        btn->setID("go-indicator-btn"_spr);

        if (auto rightMenu = this->getChildByID("right-button-menu")) {
            rightMenu->addChild(btn);
            rightMenu->updateLayout();
        } else {
            auto winSize = CCDirector::sharedDirector()->getWinSize();
            auto menu = CCMenu::create();
            menu->setID("go-indicator-fallback-menu"_spr);
            menu->setPosition({winSize.width - 36.f, winSize.height / 2.f - 40.f});
            btn->setPosition({0.f, 0.f});
            menu->addChild(btn);
            this->addChild(menu, 10);
        }
    }

    void onOpenIndicators(CCObject*) {
        if (auto playLayer = PlayLayer::get()) {
            GoIndicatorListPopup::create(playLayer->m_level)->show();
        }
    }
};
