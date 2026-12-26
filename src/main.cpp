#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <dankmeme.globed2/soft-link/API.hpp>
#include <algorithm>
#include <cmath>

using namespace geode::prelude;
namespace api = globed::api;

// Add new orbit types here: give it a name and an offset in getOffset
static constexpr int STYLE_COUNT = 5;
static char const* STYLE_NAMES[STYLE_COUNT] = { "Circle", "Wide", "Tall", "Figure 8", "Spiral" };

static CCPoint getOffset(int style, float a) {
    float r = 45.f; // orbit size
    switch (style) {
        case 1: return { std::cos(a) * r * 2.f, std::sin(a) * r * .5f };
        case 2: return { std::cos(a) * r * .5f, std::sin(a) * r * 2.f };
        case 3: return { std::sin(a) * r * 1.8f, std::sin(a * 2.f) * r * .8f };
        case 4: {
            float grow = r * (1.f + .7f * std::sin(a * .25f));
            return { std::cos(a) * grow, std::sin(a) * grow };
        }
        default: return { std::cos(a) * r, std::sin(a) * r };
    }
}

static CCMenuItemSpriteExtra* makeArrow(CCObject* target, SEL_MenuHandler handler, bool flip) {
    auto sprite = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
    sprite->setScale(.5f);
    sprite->setFlipX(flip);
    return CCMenuItemSpriteExtra::create(sprite, target, handler);
}

class $modify(OrbitPlayLayer, PlayLayer) {
    struct Fields {
        int target = 0; // account id, 0 = off
        int style = 0;
        float angle = 0.f;
        bool needReset = false;
        bool dualBall = false;
        CCNode* hud = nullptr;
        CCLabelBMFont* name = nullptr;
        CCLabelBMFont* styleName = nullptr;
    };

    // position of the followed player, in the same coordinates as your icon
    bool targetPosition(CCPoint& out) {
        if (m_fields->target == 0) return false;
        auto remote = api::game::getPlayer(m_fields->target);
        auto visual = remote ? api::player::getFirst(remote) : nullptr;
        if (!visual) return false;
        auto node = reinterpret_cast<CCNode*>(visual);
        if (!node->getParent() || !m_player1->getParent()) return false;
        auto world = node->getParent()->convertToWorldSpace(node->getPosition());
        out = m_player1->getParent()->convertToNodeSpace(world);
        return true;
    }

    void createHud() {
        auto win = CCDirector::get()->getWinSize();
        float x = win.width / 2.f;
        float y = 30.f;

        auto hud = CCNode::create();
        auto menu = CCMenu::create();
        menu->setPosition({ 0.f, 0.f });

        auto left = makeArrow(this, menu_selector(OrbitPlayLayer::onPrev), false);
        left->setPosition({ x - 80.f, y });
        menu->addChild(left);

        auto right = makeArrow(this, menu_selector(OrbitPlayLayer::onNext), true);
        right->setPosition({ x + 80.f, y });
        menu->addChild(right);

        auto sprite = ButtonSprite::create("Style");
        sprite->setScale(.45f);
        auto style = CCMenuItemSpriteExtra::create(
            sprite, this, menu_selector(OrbitPlayLayer::onStyle));
        style->setPosition({ x + 130.f, y });
        menu->addChild(style);
        auto dualSprite = ButtonSprite::create("Dual Ball");
        dualSprite->setScale(.45f);
        auto dual = CCMenuItemSpriteExtra::create(
            dualSprite, this, menu_selector(OrbitPlayLayer::onDualBall));
        dual->setPosition({ x - 140.f, y });
        menu->addChild(dual);
        hud->addChild(menu);

        auto name = CCLabelBMFont::create(" ", "bigFont.fnt");
        name->setPosition({ x, y + 6.f });
        hud->addChild(name);

        auto styleName = CCLabelBMFont::create(" ", "goldFont.fnt");
        styleName->setPosition({ x, y - 12.f });
        hud->addChild(styleName);

        m_uiLayer->addChild(hud, 100);
        m_fields->hud = hud;
        m_fields->name = name;
        m_fields->styleName = styleName;
    }

    std::string targetName() {
        if (m_fields->target != 0) {
            if (auto remote = api::game::getPlayer(m_fields->target)) {
                return api::player::getUsername(remote);
            }
        }
        return "Off";
    }

    void updateHud() {
        if (m_fields->target != 0 && !m_fields->hud) this->createHud();
        if (!m_fields->hud) return;
        m_fields->hud->setVisible(m_fields->target != 0);
        m_fields->name->setString(this->targetName().c_str());
        m_fields->name->limitLabelWidth(120.f, .5f, .1f);
        m_fields->styleName->setString(STYLE_NAMES[m_fields->style]);
        m_fields->styleName->setScale(.4f);
    }

    void setTarget(int id) {
        if (id == m_fields->target) return;
        if (id != 0) {
            // no progress is saved for the rest of this level session
            api::game::enablePermanentSafeMode();
            api::game::toggleCullingEnabled(false);
            m_fields->needReset = false;
        } else {
            api::game::toggleCullingEnabled(true);
            m_fields->needReset = true; // respawn normally
        }
        m_fields->target = id;
        this->updateHud();
    }

    void cycle(int step) {
        std::vector<int> options = api::game::getPlayerIds();
        std::sort(options.begin(), options.end());
        options.insert(options.begin(), 0); // "Off"

        auto it = std::find(options.begin(), options.end(), m_fields->target);
        int index = it == options.end() ? 0 : static_cast<int>(it - options.begin());
        int size = static_cast<int>(options.size());
        this->setTarget(options[(index + step + size) % size]);
    }

    void onPrev(CCObject*) { this->cycle(-1); }
    void onNext(CCObject*) { this->cycle(1); }
    void onStyle(CCObject*) {
        m_fields->style = (m_fields->style + 1) % STYLE_COUNT;
        this->updateHud();
    }

    void onDualBall(CCObject*) {
        m_fields->dualBall = !m_fields->dualBall;
        if (!m_fields->dualBall) m_fields->needReset = true; // respawn back to normal
    }

    // runs every frame so it comes back after a respawn or a portal
    void forceDualBall() {
        if (!m_gameState.m_isDualMode) {
            this->toggleDualMode(nullptr, true, m_player1, true);
        }
        for (auto player : { m_player1, m_player2 }) {
            if (player && !player->m_isBall) player->toggleRollMode(true, true);
        }
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        if (m_fields->needReset) {
            m_fields->needReset = false;
            this->resetLevel();
            return;
        }
        if (m_fields->target == 0) return;

        auto remote = api::game::getPlayer(m_fields->target);
        if (!remote) { // they left
            this->setTarget(0);
            return;
        }
        if (m_fields->dualBall) this->forceDualBall();

        CCPoint center;
        if (!this->targetPosition(center)) return;

        m_fields->angle += dt * 4.f; // orbit speed
        auto offset = getOffset(m_fields->style, m_fields->angle);
        CCPoint pos = { center.x + offset.x, center.y + offset.y };
        m_player1->m_position = pos;
        m_player1->setPosition(pos);

        if (m_fields->dualBall && m_player2) { // second ball on the opposite side
            CCPoint other = { center.x - offset.x, center.y - offset.y };
            m_player2->m_position = other;
            m_player2->setPosition(other);
        }
    }

    // you can't die while orbiting (safe mode is already on)
    void destroyPlayer(PlayerObject* player, GameObject* object) {
        if (m_fields->target != 0) return;
        PlayLayer::destroyPlayer(player, object);
    }
};

// camera follows the other player: pretend your icon is where theirs is
class $modify(OrbitCamera, GJBaseGameLayer) {
    void updateCamera(float dt) {
        auto play = static_cast<OrbitPlayLayer*>(PlayLayer::get());
        CCPoint center;
        if (!play || static_cast<GJBaseGameLayer*>(play) != this || !play->targetPosition(center)) {
            GJBaseGameLayer::updateCamera(dt);
            return;
        }
        auto oldPosition = m_player1->m_position;
        auto oldNode = m_player1->getPosition();
        m_player1->m_position = center;
        m_player1->setPosition(center);
        GJBaseGameLayer::updateCamera(dt);
        m_player1->m_position = oldPosition;
        m_player1->setPosition(oldNode);
    }
};

class $modify(OrbitPauseLayer, PauseLayer) {
    struct Fields {
        CCLabelBMFont* label = nullptr;
    };

    void customSetup() {
        PauseLayer::customSetup();
        if (!api::available() || !api::game::isActive()) return;

        auto win = CCDirector::get()->getWinSize();
        float x = win.width - 90.f;
        float y = 22.f;

        auto menu = CCMenu::create();
        menu->setPosition({ 0.f, 0.f });

        auto left = makeArrow(this, menu_selector(OrbitPauseLayer::onPrev), false);
        left->setPosition({ x - 70.f, y });
        menu->addChild(left);

        auto right = makeArrow(this, menu_selector(OrbitPauseLayer::onNext), true);
        right->setPosition({ x + 70.f, y });
        menu->addChild(right);

        this->addChild(menu, 10);

        auto label = CCLabelBMFont::create(" ", "bigFont.fnt");
        label->setPosition({ x, y });
        this->addChild(label, 10);
        m_fields->label = label;
        this->updateLabel();
    }

    void updateLabel() {
        auto play = static_cast<OrbitPlayLayer*>(PlayLayer::get());
        if (!play || !m_fields->label) return;
        auto text = "Orbit: " + play->targetName();
        m_fields->label->setString(text.c_str());
        m_fields->label->limitLabelWidth(110.f, .5f, .1f);
    }

    void cycle(int step) {
        auto play = static_cast<OrbitPlayLayer*>(PlayLayer::get());
        if (!play) return;
        play->cycle(step);
        this->updateLabel();
    }

    void onPrev(CCObject*) { this->cycle(-1); }
    void onNext(CCObject*) { this->cycle(1); }
};
