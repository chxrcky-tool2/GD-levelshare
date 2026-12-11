#include <Geode/Geode.hpp>
#include <Geode/modify/LevelBrowserLayer.hpp>
#include <algorithm>
#include <cctype>

using namespace geode::prelude;

static std::string stripWhitespace(std::string const& text) {
    std::string out;
    out.reserve(text.size());
    for (unsigned char c : text) {
        if (!std::isspace(c)) out.push_back(static_cast<char>(c));
    }
    return out;
}

static bool looksLikeXml(std::string const& text) {
    for (unsigned char c : text) {
        if (std::isspace(c)) continue;
        return c == '<';
    }
    return false;
}

static std::string stemOf(std::string const& path) {
    auto slash = path.find_last_of("/\\");
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    auto dot = name.find_last_of('.');
    if (dot != std::string::npos && dot > 0) name.erase(dot);
    return name;
}

static Result<std::string> readLevelXml(std::string const& path) {
    auto read = file::readString(path);
    if (!read) {
        return Err(fmt::format("Could not read the file: {}", read.unwrapErr()));
    }

    std::string text = read.unwrap();

    if (text.size() >= 3 &&
        static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF) {
        text.erase(0, 3);
    }

    if (looksLikeXml(text)) {
        return Ok(text);
    }

    std::string packed = stripWhitespace(text);
    if (packed.empty()) {
        return Err("The file is empty");
    }

    std::string xml = ZipUtils::decompressString(packed, false, 11).c_str();
    if (!looksLikeXml(xml)) {
        return Err("This is not a valid level file");
    }

    return Ok(xml);
}

static Result<std::string> importLevel(std::string const& path) {
    auto xmlResult = readLevelXml(path);
    if (!xmlResult) {
        return Err(xmlResult.unwrapErr());
    }
    std::string xml = xmlResult.unwrap();

    DS_Dictionary dict;
    if (!dict.loadRootSubDictFromString(xml)) {
        return Err("This is not a valid level file");
    }

    auto level = GJGameLevel::create();
    level->dataLoaded(&dict);

    if (level->m_levelString.empty()) {
        return Err("No level data was found in this file");
    }

    level->m_levelID = 0;
    level->m_levelType = GJLevelType::Editor;
    level->m_isEditable = true;
    if (level->m_levelName.empty()) {
        level->m_levelName = stemOf(path);
    }

    std::string name = level->m_levelName;
    LocalLevelManager::get()->m_localLevels->insertObject(level, 0);
    return Ok(name);
}

class $modify(GmdImportBrowser, LevelBrowserLayer) {
    struct Fields {
        async::TaskHolder<Result<std::optional<asp::fs::Path>, std::string>> m_taskHolder;
        bool m_busy = false;
    };

    bool init(GJSearchObject* search) {
        if (!LevelBrowserLayer::init(search)) return false;
        if (search->m_searchType != SearchType::MyLevels) return true;

        auto winSize = CCDirector::get()->getWinSize();

        auto sprite = CircleButtonSprite::createWithSpriteFrameName(
            "folderIcon_001.png", 1.0f, CircleBaseColor::Green, CircleBaseSize::Medium
        );
        sprite->setScale(0.8f);

        auto button = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(GmdImportBrowser::onImportLevel));
        button->setID("import-button"_spr);

        auto menu = CCMenu::create();
        menu->setID("import-menu"_spr);
        menu->setPosition({winSize.width - 40.f, winSize.height - 40.f});
        menu->addChild(button);
        this->addChild(menu, 10);

        return true;
    }

    void onImportLevel(CCObject*) {
        if (m_fields->m_busy) return;

        file::FilePickOptions options;
        options.filters.push_back({"GD levels", {"*.gmd", "*.gdlevel", "*.gdlvl"}});
        options.filters.push_back({"GMD level", {"*.gmd"}});
        options.filters.push_back({"GD level export", {"*.gdlevel", "*.gdlvl"}});

        m_fields->m_busy = true;

        m_fields->m_taskHolder.spawn(
            "Level Import Task",
            file::pick(file::PickMode::OpenFile, options),
            [this](Result<std::optional<asp::fs::Path>, std::string> result) {
                m_fields->m_busy = false;

                if (result.isErr()) {
                    FLAlertLayer::create("Import Failed", result.unwrapErr().c_str(), "OK")->show();
                    return;
                }

                auto optPath = result.unwrap();
                if (!optPath.has_value()) return;

                std::string path = optPath.value().c_str();
                auto importResult = importLevel(path);
                if (!importResult) {
                    FLAlertLayer::create("Import Failed", importResult.unwrapErr().c_str(), "OK")->show();
                    return;
                }

                Notification::create(
                    fmt::format("Imported {}", importResult.unwrap()),
                    NotificationIcon::Success
                )->show();

                auto scene = LevelBrowserLayer::scene(GJSearchObject::create(SearchType::MyLevels));
                CCDirector::get()->replaceScene(CCTransitionFade::create(0.5f, scene));
            }
        );
    }
};
