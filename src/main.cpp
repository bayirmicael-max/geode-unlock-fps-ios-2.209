#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/OverlayManager.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/OptionsLayer.hpp>
#include <Geode/modify/CCDirector.hpp>

#include <algorithm>
#include <cmath>

using namespace geode::prelude;

typedef bool SettingBool;
typedef int64_t SettingInt;

extern "C" void setIosHardwareTargetFps(int fps) __attribute__((weak));

static constexpr int DEFAULT_FPS = 120;
static constexpr int MIN_FPS = 30;
static constexpr int MAX_FPS = 120;

static bool g_gameReady = false;
static bool g_applyingFps = false;

static bool getBoolSetting(std::string_view key) {
    return Mod::get()->getSettingValue< SettingBool >(key);
}

static int64_t getIntSetting(std::string_view key) {
    return Mod::get()->getSettingValue< SettingInt >(key);
}

static void setBoolSetting(std::string_view key, bool val) {
    Mod::get()->setSettingValue< SettingBool >(key, val);
}

static void setIntSetting(std::string_view key, int64_t val) {
    Mod::get()->setSettingValue< SettingInt >(key, val);
}

static float getFloatSaved(std::string_view key, float def) {
    return Mod::get()->getSavedValue< float >(key, def);
}

static void setFloatSaved(std::string_view key, float val) {
    Mod::get()->setSavedValue< float >(key, val);
}

static void updateHardwareFps(int fps) {
    if (setIosHardwareTargetFps) {
        setIosHardwareTargetFps(fps);
    }
}

class LiveFPSCounter : public CCNode {
protected:
    CCLabelBMFont* m_label = nullptr;
    int m_frames = 0;
    float m_elapsed = 0.f;

    bool init() override {
        if (!CCNode::init()) return false;

        m_label = CCLabelBMFont::create("60 FPS", "chatFont.fnt");
        if (!m_label) return false;

        auto winSize = CCDirector::sharedDirector()->getWinSize();
        m_label->setAnchorPoint({0.f, 1.f});
        m_label->setPosition({8.f, winSize.height - 6.f});
        m_label->setScale(0.75f);
        m_label->setOpacity(220);
        this->addChild(m_label);

        this->scheduleUpdate();
        return true;
    }

    void update(float dt) override {
        m_frames++;
        m_elapsed += dt;
        if (m_elapsed >= 0.25f) {
            int realFps = static_cast< int >(std::round(static_cast< float >(m_frames) / m_elapsed));
            if (m_label) {
                m_label->setString(fmt::format("{} FPS", realFps).c_str());
            }
            m_frames = 0;
            m_elapsed = 0.f;
        }
    }

public:
    static LiveFPSCounter* create() {
        auto ret = new LiveFPSCounter();
        if (ret && ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

static void updateLiveFpsOverlay(bool show) {
    auto overlay = OverlayManager::get();
    if (!overlay) return;

    auto existing = overlay->getChildByID("ios-live-fps-label"_spr);
    if (show) {
        if (!existing) {
            if (auto counter = LiveFPSCounter::create()) {
                counter->setID("ios-live-fps-label"_spr);
                counter->setZOrder(99);
                overlay->addChild(counter);
            }
        } else {
            existing->setVisible(true);
        }
    } else if (existing) {
        existing->setVisible(false);
    }
}

static void applyFpsSettings() {
    if (!g_gameReady || !Mod::get() || g_applyingFps) return;
    g_applyingFps = true;

    bool enabled = getBoolSetting("unlock-fps");
    bool showCounter = getBoolSetting("show-fps-counter");
    int targetFps = static_cast< int >(getIntSetting("fps"));
    if (targetFps <= 0) targetFps = DEFAULT_FPS;
    targetFps = std::clamp(targetFps, MIN_FPS, MAX_FPS);

    auto gm = GameManager::sharedState();
    auto app = CCApplication::sharedApplication();
    auto director = CCDirector::sharedDirector();

    if (gm) {
        gm->setGameVariable("0115", showCounter);
    }
    updateLiveFpsOverlay(showCounter);

    int effectiveFps = enabled ? targetFps : 60;
    double interval = 1.0 / static_cast< double >(effectiveFps);

    if (gm) {
        gm->setGameVariable("0030", !enabled);
        gm->setIntGameVariable("0116", effectiveFps);
        gm->updateCustomFPS();
    }

    if (app) {
        app->setAnimationInterval(interval);
    }
    if (director) {
        director->setAnimationInterval(interval);
    }
    updateHardwareFps(effectiveFps);

    g_applyingFps = false;
}

class FPSQuickPopup;
static FPSQuickPopup* s_activePopup = nullptr;

class FPSQuickPopup : public geode::Popup {
protected:
    CCLabelBMFont* m_fpsLabel = nullptr;
    Slider* m_slider = nullptr;
    CCMenuItemToggler* m_unlockToggle = nullptr;
    CCMenuItemToggler* m_counterToggle = nullptr;

    bool init() override {
        if (!Popup::init(330.f, 235.f)) return false;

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
        m_slider->setPosition({m_size.width / 2.f, m_size.height - 92.f});
        m_slider->setValue(
            static_cast< float >(currentFps - MIN_FPS) / static_cast< float >(MAX_FPS - MIN_FPS)
        );
        m_mainLayer->addChild(m_slider);

        auto toggleMenu = CCMenu::create();
        toggleMenu->setPosition({m_size.width / 2.f, m_size.height - 134.f});

        m_unlockToggle = CCMenuItemToggler::createWithStandardSprites(
            this,
            menu_selector(FPSQuickPopup::onToggleUnlock),
            0.7f
        );
        m_unlockToggle->toggle(enabled);
        m_unlockToggle->setPosition({-125.f, 0.f});
        toggleMenu->addChild(m_unlockToggle);

        auto unlockLabel = CCLabelBMFont::create("Unlock FPS", "bigFont.fnt");
        unlockLabel->setScale(0.42f);
        unlockLabel->setAnchorPoint({0.f, 0.5f});
        unlockLabel->setPosition({-107.f, 0.f});
        toggleMenu->addChild(unlockLabel);

        m_counterToggle = CCMenuItemToggler::createWithStandardSprites(
            this,
            menu_selector(FPSQuickPopup::onToggleCounter),
            0.7f
        );
        m_counterToggle->toggle(showCounter);
        m_counterToggle->setPosition({15.f, 0.f});
        toggleMenu->addChild(m_counterToggle);

        auto counterLabel = CCLabelBMFont::create("Show FPS", "bigFont.fnt");
        counterLabel->setScale(0.42f);
        counterLabel->setAnchorPoint({0.f, 0.5f});
        counterLabel->setPosition({33.f, 0.f});
        toggleMenu->addChild(counterLabel);

        m_mainLayer->addChild(toggleMenu);

        auto btnMenu = CCMenu::create();
        btnMenu->setPosition({m_size.width / 2.f, 44.f});
        btnMenu->setContentSize({300.f, 40.f});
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

        auto optSpr = ButtonSprite::create("Options", "goldFont.fnt", "GJ_button_02.png", 0.7f);
        optSpr->setScale(0.65f);
        auto optBtn = CCMenuItemSpriteExtra::create(optSpr, this, menu_selector(FPSQuickPopup::onOptions));
        btnMenu->addChild(optBtn);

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

    void refreshLabel() {
        if (!m_fpsLabel) return;
        int fps = std::clamp(static_cast< int >(getIntSetting("fps")), MIN_FPS, MAX_FPS);
        bool enabled = getBoolSetting("unlock-fps");
        m_fpsLabel->setString(
            fmt::format("Target FPS: {} {}", fps, enabled ? "(ON)" : "(OFF)").c_str()
        );
    }

    void updateFps(int fps) {
        fps = std::clamp(fps, MIN_FPS, MAX_FPS);
        setBoolSetting("unlock-fps", true);
        setIntSetting("fps", fps);
        applyFpsSettings();

        if (m_unlockToggle) {
            m_unlockToggle->toggle(true);
        }
        refreshLabel();
        if (m_slider) {
            m_slider->setValue(
                static_cast< float >(fps - MIN_FPS) / static_cast< float >(MAX_FPS - MIN_FPS)
            );
        }
    }

    void onSliderChanged(CCObject*) {
        if (!m_slider) return;
        int fps = MIN_FPS + static_cast< int >(std::round(m_slider->getValue() * (MAX_FPS - MIN_FPS)));
        updateFps(fps);
    }

    void onPreset(CCObject* sender) {
        if (!sender) return;
        updateFps(sender->getTag());
    }

    void onToggleUnlock(CCObject* sender) {
        auto toggler = static_cast< CCMenuItemToggler* >(sender);
        bool nextVal = toggler ? !toggler->isToggled() : !getBoolSetting("unlock-fps");
        setBoolSetting("unlock-fps", nextVal);
        applyFpsSettings();
        refreshLabel();
    }

    void onToggleCounter(CCObject* sender) {
auto toggler = static_cast< CCMenuItemToggler* >(sender);
bool nextVal = toggler ? !toggler->isToggled() : !getBoolSetting("show-fps-counter");
setBoolSetting("show-fps-counter", nextVal);
applyFpsSettings();
}
void onOptions(CCObject*) {
if (auto scene = CCDirector::sharedDirector()->getRunningScene()) {
if (auto layer = OptionsLayer::create()) {
scene->addChild(layer, 100);
}
}
}
public:
static FPSQuickPopup* create() {
auto ret = new FPSQuickPopup();
if (ret && ret->init()) {
ret->autorelease();
return ret;
}
delete ret;
return nullptr;
}
static void togglePopup() {
if (s_activePopup) {
s_activePopup->onClose(nullptr);
return;
}
if (auto popup = FPSQuickPopup::create()) {
popup->show();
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
float savedX = std::clamp(getFloatSaved("float-btn-x", 28.f), 18.f, winSize.width - 18.f);
float savedY = std::clamp(getFloatSaved("float-btn-y", winSize.height / 2.f), 18.f, winSize.height - 18.f);
m_sprite->setPosition({savedX, savedY});
this->setTouchEnabled(true);
this->setTouchMode(kCCTouchesOneByOne);
this->setTouchPriority(-500);
return true;
}
void registerWithTouchDispatcher() override {
CCDirector::sharedDirector()->getTouchDispatcher()->addTargetedDelegate(this, -500, true);
}
bool ccTouchBegan(CCTouch* touch, CCEvent*) override {
if (!m_sprite || !this->isVisible()) return false;
CCPoint touchPos = this->convertTouchToNodeSpace(touch);
CCRect bounds = m_sprite->boundingBox();
bounds.origin.x -= 6.f;
bounds.origin.y -= 6.f;
bounds.size.width += 12.f;
bounds.size.height += 12.f;
if (!bounds.containsPoint(touchPos)) {
return false;
}
m_isTouching = true;
m_isDragging = false;
m_touchStart = touchPos;
m_btnStart = m_sprite->getPosition();
m_sprite->setScale(0.78f);
return true;
}
void ccTouchMoved(CCTouch* touch, CCEvent*) override {
if (!m_isTouching || !m_sprite) return;
CCPoint touchPos = this->convertTouchToNodeSpace(touch);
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
CCPoint pos = m_sprite->getPosition();
setFloatSaved("float-btn-x", pos.x);
setFloatSaved("float-btn-y", pos.y);
m_isDragging = false;
} else {
FPSQuickPopup::togglePopup();
}
}
void ccTouchCancelled(CCTouch* touch, CCEvent* event) override {
ccTouchEnded(touch, event);
}
public:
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
static void ensureFloatingButton() {
auto overlay = OverlayManager::get();
if (!overlay) return;
if (!overlay->getChildByID("ios-fps-floating-btn"_spr)) {
if (auto btn = DraggableFPSButton::create()) {
btn->setID("ios-fps-floating-btn"_spr);
btn->setZOrder(100);
overlay->addChild(btn);
}
}
}
class $modify(FPSDirector, CCDirector) {
void setAnimationInterval(double interval) override {
if (g_gameReady && Mod::get() && !g_applyingFps && getBoolSetting("unlock-fps")) {
int targetFps = std::clamp(static_cast< int >(getIntSetting("fps")), MIN_FPS, MAX_FPS);
interval = 1.0 / static_cast< double >(targetFps);
updateHardwareFps(targetFps);
}
CCDirector::setAnimationInterval(interval);
}
};
class $modify(FPSMenuLayer, MenuLayer) {
bool init() override {
if (!MenuLayer::init()) return false;
g_gameReady = true;
applyFpsSettings();
ensureFloatingButton();
return true;
}
};
class $modify(FPSOptionsLayer, OptionsLayer) {
void onExit() override {
OptionsLayer::onExit();
applyFpsSettings();
}
};
static void onSettingBoolChanged(SettingBool) {
applyFpsSettings();
}
static void onSettingIntChanged(SettingInt) {
applyFpsSettings();
}
$on_mod(Loaded) {
geode::listenForSettingChanges< SettingBool >("unlock-fps", onSettingBoolChanged);
geode::listenForSettingChanges< SettingInt >("fps", onSettingIntChanged);
geode::listenForSettingChanges< SettingBool >("show-fps-counter", onSettingBoolChanged);
}
