#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <cmath>

using namespace geode::prelude;

// finds every player in the level that isn't you (Globed players)
static void findPlayers(CCNode* node, PlayLayer* play, std::vector<PlayerObject*>& out) {
    if (auto player = typeinfo_cast<PlayerObject*>(node)) {
        if (player != play->m_player1 && player != play->m_player2 && player->isVisible()) {
            out.push_back(player);
        }
        return;
    }
    if (!node->getChildren()) return;
    for (auto child : CCArrayExt<CCNode*>(node->getChildren())) {
        findPlayers(child, play, out);
    }
}

// best guess at the name: a text label grouped with that player
static std::string playerName(PlayerObject* player, int number) {
    auto parent = player->getParent();
    if (parent && parent->getChildrenCount() < 10) {
        for (auto child : CCArrayExt<CCNode*>(parent->getChildren())) {
            if (auto label = typeinfo_cast<CCLabelBMFont*>(child)) return label->getString();
            if (!child->getChildren() || child->getChildrenCount() > 10) continue;
            for (auto inner : CCArrayExt<CCNode*>(child->getChildren())) {
                if (auto label = typeinfo_cast<CCLabelBMFont*>(inner)) return label->getString();
            }
        }
    }
    return fmt::format("Player {}", number);
}

class $modify(OrbitPlayLayer, PlayLayer) {
    struct Fields {
        Ref<PlayerObject> target;
        SimplePlayer* ghost = nullptr;
        float angle = 0.f;
    };

    void setTarget(PlayerObject* target) {
        m_fields->target = target;
        if (!target) {
            if (m_fields->ghost) m_fields->ghost->setVisible(false);
            return;
        }
        if (!m_fields->ghost) {
            auto gm = GameManager::get();
            auto ghost = SimplePlayer::create(gm->getPlayerFrame());
            ghost->setColors(
                gm->colorForIdx(gm->getPlayerColor()),
                gm->colorForIdx(gm->getPlayerColor2())
            );
            m_objectLayer->addChild(ghost, 1000);
            m_fields->ghost = ghost;
        }
        m_fields->ghost->setVisible(true);
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        auto ghost = m_fields->ghost;
        auto target = m_fields->target;
        if (!ghost || !target) return;
        auto parent = target->getParent();
        if (!parent) { // they left
            this->setTarget(nullptr);
            return;
        }
        m_fields->angle += dt * 4.f; // orbit speed
        auto world = parent->convertToWorldSpace(target->getPosition());
        auto center = m_objectLayer->convertToNodeSpace(world);
        float radius = 45.f; // orbit size
        ghost->setPosition({
            center.x + std::cos(m_fields->angle) * radius,
            center.y + std::sin(m_fields->angle) * radius
        });
    }
};

class $modify(OrbitPauseLayer, PauseLayer) {
    struct Fields {
        CCMenu* list = nullptr;
        std::vector<Ref<PlayerObject>> players;
    };

    CCMenuItemSpriteExtra* makeButton(std::string const& text, int tag, SEL_MenuHandler handler) {
        auto sprite = ButtonSprite::create(text.c_str());
        sprite->setScale(.5f);
        auto button = CCMenuItemSpriteExtra::create(sprite, this, handler);
        button->setTag(tag);
        return button;
    }

    void customSetup() {
        PauseLayer::customSetup();
        auto win = CCDirector::get()->getWinSize();
        auto menu = CCMenu::create();
        menu->setPosition({ 0.f, 0.f });
        auto button = makeButton("Orbit", 0, menu_selector(OrbitPauseLayer::onOrbit));
        button->setPosition({ win.width - 40.f, 20.f });
        menu->addChild(button);
        this->addChild(menu, 10);
    }

    void onOrbit(CCObject*) {
        if (m_fields->list) {
            m_fields->list->removeFromParent();
            m_fields->list = nullptr;
            return;
        }
        auto play = PlayLayer::get();
        if (!play) return;

        std::vector<PlayerObject*> found;
        findPlayers(play->m_objectLayer, play, found);
        if (found.size() > 8) found.resize(8);
        m_fields->players.assign(found.begin(), found.end());

        auto win = CCDirector::get()->getWinSize();
        auto list = CCMenu::create();
        list->setPosition({ 0.f, 0.f });
        float x = win.width - 60.f;
        float y = 45.f;

        auto off = makeButton("Off", -1, menu_selector(OrbitPauseLayer::onPick));
        off->setPosition({ x, y });
        list->addChild(off);

        for (int i = 0; i < static_cast<int>(found.size()); ++i) {
            y += 24.f;
            auto item = makeButton(playerName(found[i], i + 1), i, menu_selector(OrbitPauseLayer::onPick));
            item->setPosition({ x, y });
            list->addChild(item);
        }
        this->addChild(list, 11);
        m_fields->list = list;

        if (found.empty()) {
            Notification::create("No other players found", NotificationIcon::Warning)->show();
        }
    }

    void onPick(CCObject* sender) {
        int index = static_cast<CCNode*>(sender)->getTag();
        auto play = static_cast<OrbitPlayLayer*>(PlayLayer::get());
        if (!play) return;
        if (index < 0) play->setTarget(nullptr);
        else if (index < static_cast<int>(m_fields->players.size())) play->setTarget(m_fields->players[index]);
        m_fields->list->removeFromParent();
        m_fields->list = nullptr;
    }
};
