#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <dankmeme.globed2/soft-link/API.hpp>
#include <algorithm>
#include <cmath>

using namespace geode::prelude;
namespace api = globed::api;

class $modify(OrbitPlayLayer, PlayLayer) {
    struct Fields {
        int target = 0; // account id, 0 = off
        float angle = 0.f;
        bool needReset = false;
    };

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
        auto visual = remote ? api::player::getFirst(remote) : nullptr;
        if (!visual) { // they left
            this->setTarget(0);
            return;
        }
        auto node = reinterpret_cast<CCNode*>(visual);
        if (!node->getParent() || !m_player1->getParent()) return;

        m_fields->angle += dt * 4.f; // orbit speed
        float radius = 45.f;         // orbit size
        auto world = node->getParent()->convertToWorldSpace(node->getPosition());
        auto center = m_player1->getParent()->convertToNodeSpace(world);
        m_player1->setPosition({
            center.x + std::cos(m_fields->angle) * radius,
            center.y + std::sin(m_fields->angle) * radius
        });
    }

    // you can't die while orbiting (safe mode is already on)
    void destroyPlayer(PlayerObject* player, GameObject* object) {
        if (m_fields->target != 0) return;
        PlayLayer::destroyPlayer(player, object);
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

        auto leftSprite = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
        leftSprite->setScale(.5f);
        auto left = CCMenuItemSpriteExtra::create(
            leftSprite, this, menu_selector(OrbitPauseLayer::onPrev));
        left->setPosition({ x - 70.f, y });
        menu->addChild(left);

        auto rightSprite = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
        rightSprite->setScale(.5f);
        rightSprite->setFlipX(true);
        auto right = CCMenuItemSpriteExtra::create(
            rightSprite, this, menu_selector(OrbitPauseLayer::onNext));
        right->setPosition({ x + 70.f, y });
        menu->addChild(right);

        this->addChild(menu, 10);

        auto label = CCLabelBMFont::create("Orbit: Off", "bigFont.fnt");
        label->setPosition({ x, y });
        this->addChild(label, 10);
        m_fields->label = label;
        this->updateLabel();
    }

    void updateLabel() {
        auto play = static_cast<OrbitPlayLayer*>(PlayLayer::get());
        if (!play || !m_fields->label) return;
        std::string text = "Orbit: Off";
        if (int id = play->m_fields->target) {
            if (auto remote = api::game::getPlayer(id)) {
                text = api::player::getUsername(remote);
            }
        }
        m_fields->label->setString(text.c_str());
        m_fields->label->limitLabelWidth(110.f, .5f, .1f);
    }

    void cycle(int step) {
        auto play = static_cast<OrbitPlayLayer*>(PlayLayer::get());
        if (!play) return;

        std::vector<int> options = api::game::getPlayerIds();
        std::sort(options.begin(), options.end());
        options.insert(options.begin(), 0); // "Off"

        auto it = std::find(options.begin(), options.end(), play->m_fields->target);
        int index = it == options.end() ? 0 : static_cast<int>(it - options.begin());
        int size = static_cast<int>(options.size());
        play->setTarget(options[(index + step + size) % size]);
        this->updateLabel();
    }

    void onPrev(CCObject*) { this->cycle(-1); }
    void onNext(CCObject*) { this->cycle(1); }
};
