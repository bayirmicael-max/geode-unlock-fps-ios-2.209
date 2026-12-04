#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/OptionsLayer.hpp>
#include <Geode/modify/VideoOptionsLayer.hpp>

using namespace geode::prelude;

extern "C" void setIosHardwareTargetFps(int fps);

static constexpr int DEFAULT_FPS = 120;
static constexpr int MIN_FPS = 30;
static constexpr int MAX_FPS = 120;

static bool g_gameReady = false;

static bool getBoolSetting(std::string_view key) {
    return Mod::get()->getSettingValue< bool >(key);
}

static int64_t getIntSetting(std::string_view key) {
    return Mod::get()->getSettingValue< int64_t >(key);
}

static void setBoolSetting(std::string_view key, bool val) {
    Mod::get()->setSettingValue< bool >(key, val);
}

static void setIntSetting(std::string_view key, int64_t val) {
    Mod::get()->setSettingValue< int64_t >(key, val);
}

static float getFloatSaved(std::string_view key, float def) {
    return Mod::get()->getSavedValue< float >(key, def);
}

static void setFloatSaved(std::string_view key, float val) {
    Mod::get()->setSavedValue< float >(key, val);
}

static void applyFpsSettings() {
    if (!g_gameReady) return;
    if (!Mod::get()) return;

    bool enabled = getBoolSetting("unlock-fps");
    bool showCounter = getBoolSetting("show-fps-counter");
    int targetFps = static_cast< int >(getIntSetting("fps"));
    if (targetFps <= 0) targetFps = DEFAULT_FPS;
    targetFps = std::clamp(targetFps, MIN_FPS, MAX_FPS);

    auto gm = GameManager::sharedState();
    auto app = CCApplication::sharedApplication();
    auto director = CCDirector::sharedDirector();

    if (gm) {
        gm->setGameVariable("0116", showCounter);
    }
    if (director) {
        director->setDisplayStats(showCounter);
    }

    if (enabled) {
        if (gm) {
            gm->setGameVariable("0030", false);
            gm->setGameVariable("0115", true);
            gm->setIntGameVariable("0116", targetFps);
        }
        double interval = 1.0 / static_cast< double >(targetFps);
        if (app) app->setAnimationInterval(interval);
        if (director) director->setAnimationInterval(interval);
        setIosHardwareTargetFps(targetFps);
    } else {
        if (gm) {
            gm->setGameVariable("0115", false);
        }
        if (app) app->setAnimationInterval(1.0 / 60.0);
        if (director) director->setAnimationInterval(1.0 / 60.0);
        setIosHardwareTargetFps(60);
    }
}

class FPSQuickPopup;
static FPSQuickPopup* s_activePopup = nullptr;

class FPSQuickPopup : public geode::Popup {
protected:
    CCLabelBMFont* m_fpsLabel = nullptr;
    Slider* m_slider = nullptr;
    CCMenuItemToggler* m_counterToggle = nullptr;

    bool init() override {
        if (!Popup::init(310.f, 225.f)) return false;
        this->setTitle("Unlock FPS (iOS)");
        s_activePopup = this;

        int currentFps = std::clamp(
            static_cast< int >(getIntSetting("fps")),
            MIN_FPS,
            MAX_FPS
        );
        bool enabled = getBoolSetting("unlock-fps");
        bool showCounter = getBoolSetting("show-fps-counter");

        m_fpsLabel = CCLabelBMFont::create(
            fmt::format("Target FPS: {} {}", currentFps, enabled ? "(ON)" : "(OFF)").c_str(),
            "bigFont.fnt"
        );
        m_fpsLabel->setScale(0.55f);
        m_fpsLabel->setPosition({m_size.width / 2.f, m_size.height - 56.f});
        m_mainLayer->addChild(m_fpsLabel);

        m_slider = Slider::create(this, menu_selector(FPSQuickPopup::onSliderChanged), 0.8f);
        m_slider->setPosition({m_size.width / 2.f, m_size.height - 90.f});
        m_slider->setValue(static_cast< float >(currentFps - MIN_FPS) / static_cast< float >(MAX_FPS - MIN_FPS));
        m_mainLayer->addChild(m_slider);

        auto toggleMenu = CCMenu::create();
        toggleMenu->setPosition({m_size.width / 2.f, m_size.height - 128.f});

        m_counterToggle = CCMenuItemToggler::createWithStandardSprites(
            this,
            menu_selector(FPSQuickPopup::onToggleCounter),
            0.7f
        );
        m_counterToggle->toggle(showCounter);
        m_counterToggle->setPosition({-85.f, 0.f});
        toggleMenu->addChild(m_counterToggle);

        auto toggleLabel = CCLabelBMFont::create("Show Top-Left FPS", "bigFont.fnt");
        toggleLabel->setScale(0.45f);
        toggleLabel->setAnchorPoint({0.f, 0.5f});
        toggleLabel->setPosition({-65.f, 0.f});
        toggleMenu->addChild(toggleLabel);

        m_mainLayer->addChild(toggleMenu);

        auto btnMenu = CCMenu::create();
        btnMenu->setPosition({m_size.width / 2.f, 42.f});
        btnMenu->setContentSize({280.f, 40.f});
        btnMenu->setLayout(
            RowLayout::create()
                ->setGap(8.f)
                ->setAxisAlignment(AxisAlignment::Center)
        );

        auto addPreset = [&](const char* label, int fpsVal) {
            auto spr = ButtonSprite::create(label, "goldFont.fnt", "GJ_button_01.png", 0.7f);
            spr->setScale(0.65f);
            auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(FPSQuickPopup::onPreset));
            btn->setTag(fpsVal);
            btnMenu->addChild(btn);
        };

        addPreset("60", 60);
        addPreset("90", 90);
        addPreset("120", 120);

        auto gfxSpr = ButtonSprite::create("Graphics", "goldFont.fnt", "GJ_button_02.png", 0.7f);
        gfxSpr->setScale(0.65f);
        auto gfxBtn = CCMenuItemSpriteExtra::create(gfxSpr, this, menu_selector(FPSQuickPopup::onGraphics));
        btnMenu->addChild(gfxBtn);

        btnMenu->updateLayout();
        m_mainLayer->addChild(btnMenu);

        return true;
    }

    void onClose(CCObject* sender) override {
        if (s_activePopup == this) {
            s_activePopup = nullptr;
        }
        Popup::onClose(sender);
    }

    void updateFps(int fps) {
        fps = std::clamp(fps, MIN_FPS, MAX_FPS);
        setBoolSetting("unlock-fps", true);
        setIntSetting("fps", fps);
        applyFpsSettings();
        if (m_fpsLabel) {
            m_fpsLabel->setString(fmt::format("Target FPS: {} (ON)", fps).c_str());
        }
        if (m_slider) {
            m_slider->setValue(static_cast< float >(fps - MIN_FPS) / static_cast< float >(MAX_FPS - MIN_FPS));
        }
    }

    void onSliderChanged(CCObject*) {
        int fps = MIN_FPS + static_cast< int >(std::round(m_slider->getValue() * (MAX_FPS - MIN_FPS)));
        updateFps(fps);
    }

    void onPreset(CCObject* sender) {
        updateFps(sender->getTag());
    }

    void onToggleCounter(CCObject*) {
        bool nextVal = !getBoolSetting("show-fps-counter");
        setBoolSetting("show-fps-counter", nextVal);
        applyFpsSettings();
    }

    void onGraphics(CCObject*) {
        if (auto layer = VideoOptionsLayer::create()) {
            layer->show();
        }
    }

public:
    static void togglePopup() {
        if (s_activePopup) {
            s_activePopup->onClose(nullptr);
            return;
        }
        auto ret = new FPSQuickPopup();
        if (ret && ret->init()) {
            ret->autorelease();
            ret->show();
        } else {
            delete ret;
        }
    }
};

class DraggableFPSButton : public CCLayer {
protected:
    CircleButtonSprite* m_sprite = nullptr;
    CCPoint m_touchStart = CCPointZero;
    CCPoint m_btnStart = CCPointZero;
    bool m_isDragging = false;
    bool m_isTouching = false;

    bool init() override {
        if (!CCLayer::init()) return false;

        m_sprite = CircleButtonSprite::createWithSpriteFrameName(
            "GJ_timeIcon_001.png",
            1.0f,
            CircleBaseColor::Green,
            CircleBaseSize::Small
        );
        if (!m_sprite) return false;

        m_sprite->setScale(0.85f);
        this->addChild(m_sprite);

        auto winSize = CCDirector::sharedDirector()->getWinSize();
        float savedX = getFloatSaved("float-btn-x", 28.f);
        float savedY = getFloatSaved("float-btn-y", winSize.height / 2.f);

        savedX = std::clamp(savedX, 18.f, winSize.width - 18.f);
        savedY = std::clamp(savedY, 18.f, winSize.height - 18.f);
        m_sprite->setPosition({savedX, savedY});

        this->updateAppearance();
        this->setTouchEnabled(true);
        this->setTouchMode(kCCTouchesOneByOne);
        this->setTouchPriority(-500);
        this->setID("floating-fps-overlay"_spr);

        return true;
    }

    void registerWithTouchDispatcher() override {
        if (auto director = CCDirector::sharedDirector()) {
            if (auto dispatcher = director->getTouchDispatcher()) {
                dispatcher->addTargetedDelegate(this, -500, true);
            }
        }
    }

    bool ccTouchBegan(CCTouch* touch, CCEvent*) override {
        if (!this->isVisible() || !m_sprite || !touch) return false;

        CCPoint touchPos = this->convertToNodeSpace(touch->getLocation());
        float radius = (m_sprite->getContentSize().width * m_sprite->getScale()) * 0.55f;

        if (touchPos.getDistance(m_sprite->getPosition()) <= radius) {
            m_isTouching = true;
            m_isDragging = false;
            m_touchStart = touchPos;
            m_btnStart = m_sprite->getPosition();
            m_sprite->setScale(0.95f);
            return true;
        }
        return false;
    }

    void ccTouchMoved(CCTouch* touch, CCEvent*) override {
        if (!m_isTouching || !m_sprite || !touch) return;

        CCPoint touchPos = this->convertToNodeSpace(touch->getLocation());
        CCPoint delta = touchPos - m_touchStart;

        if (!m_isDragging && delta.getLength() > 8.f) {
            m_isDragging = true;
        }

        if (m_isDragging) {
            auto winSize = CCDirector::sharedDirector()->getWinSize();
            float newX = std::clamp(m_btnStart.x + delta.x, 18.f, winSize.width - 18.f);
float newY = std::clamp(m_btnStart.y + delta.y, 18.f, winSize.height - 18.f);
m_sprite->setPosition({newX, newY});
}
}
void ccTouchEnded(CCTouch*, CCEvent*) override {
if (!m_isTouching || !m_sprite) return;
m_sprite->setScale(0.85f);
m_isTouching = false;
if (m_isDragging) {
setFloatSaved("float-btn-x", m_sprite->getPositionX());
setFloatSaved("float-btn-y", m_sprite->getPositionY());
} else {
FPSQuickPopup::togglePopup();
}
m_isDragging = false;
}
void ccTouchCancelled(CCTouch* touch, CCEvent* event) override {
this->ccTouchEnded(touch, event);
}
public:
void updateAppearance() {
bool visible = getBoolSetting("show-floating-button");
this->setVisible(visible);
int opacityPct = static_cast< int >(getIntSetting("floating-button-opacity"));
opacityPct = std::clamp(opacityPct, 20, 100);
if (m_sprite) {
m_sprite->setOpacity(static_cast< GLubyte >(std::round((opacityPct / 100.f) * 255.f)));
}
}
static DraggableFPSButton* create() {
auto ret = new DraggableFPSButton();
if (ret && ret->init()) {
ret->autorelease();
return ret;
}
delete ret;
return nullptr;
}
};
static DraggableFPSButton* g_floatingBtn = nullptr;
static void ensureFloatingButton() {
if (!g_gameReady) return;
if (!g_floatingBtn) {
if (auto overlay = OverlayManager::get()) {
if (auto btn = DraggableFPSButton::create()) {
g_floatingBtn = btn;
overlay->addChild(btn, 100);
}
}
} else {
g_floatingBtn->updateAppearance();
}
}
$on_mod(Loaded) {
listenForSettingChanges< bool >("unlock-fps",  { applyFpsSettings(); });
listenForSettingChanges< int64_t >("fps",  { applyFpsSettings(); });
listenForSettingChanges< bool >("show-fps-counter",  { applyFpsSettings(); });
listenForSettingChanges< bool >("show-floating-button",  { ensureFloatingButton(); });
listenForSettingChanges< int64_t >("floating-button-opacity",  { ensureFloatingButton(); });
}
class $modify(FPSMenuLayer, MenuLayer) {
bool init() {
if (!MenuLayer::init()) return false;
Loader::get()->queueInMainThread([] {
g_gameReady = true;
applyFpsSettings();
ensureFloatingButton();
});
return true;
}
};
class $modify(UnlockGraphicsOptionsLayer, OptionsLayer) {
void customSetup() {
OptionsLayer::customSetup();
if (!getBoolSetting("unlock-graphics-menu")) return;
if (auto menu = this->m_mainLayer->getChildByType< CCMenu >(0)) {
auto spr = ButtonSprite::create("Graphics", "goldFont.fnt", "GJ_button_01.png", 0.8f);
spr->setScale(0.75f);
auto btn = CCMenuItemSpriteExtra::create(
spr, this, menu_selector(UnlockGraphicsOptionsLayer::onOpenVideoOptions)
);
btn->setID("graphics-button"_spr);
menu->addChild(btn);
menu->updateLayout();
}
}
void onOpenVideoOptions(CCObject*) {
if (auto layer = VideoOptionsLayer::create()) {
layer->show();
}
}
};
