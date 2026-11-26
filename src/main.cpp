#include <Geode/Geode.hpp>
#include <Geode/modify/LevelBrowserLayer.hpp>
#include <filesystem>

using namespace geode::prelude;

static Result<> importGmd(std::filesystem::path const& path) {
    auto read = file::readString(path.string());
    if (!read) {
        return Err(fmt::format("Could not read the file: {}", read.unwrapErr()));
    }
    std::string text = read.unwrap();

    DS_Dictionary dict;
    if (!dict.loadRootSubDictFromString(text)) {
        return Err("This is not a valid .gmd file");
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
        level->m_levelName = path.stem().string();
    }

    LocalLevelManager::get()->m_localLevels->insertObject(level, 0);
    return Ok();
}

class $modify(GmdImportBrowser, LevelBrowserLayer) {
    struct Fields {
        async::TaskHolder<Result<std::optional<asp::fs::Path>, std::string>> m_taskHolder;
    };

    bool init(GJSearchObject* search) {
        if (!LevelBrowserLayer::init(search)) return false;
        if (search->m_searchType != SearchType::MyLevels) return true;

        auto winSize = CCDirector::get()->getWinSize();

        auto sprite = ButtonSprite::create("Import", "goldFont.fnt", "GJ_button_01.png", 0.8f);
        sprite->setScale(0.7f);

        auto button = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(GmdImportBrowser::onImportGmd));

        auto menu = CCMenu::create();
        menu->setPosition({winSize.width - 50.f, winSize.height - 28.f});
        menu->addChild(button);
        this->addChild(menu, 10);

        return true;
    }

    void onImportGmd(CCObject*) {
        file::FilePickOptions options;
        options.filters.push_back({"GMD level", {"*.gmd"}});

        m_fields->m_taskHolder.spawn(
            "GMD Import Task",
            file::pick(file::PickMode::OpenFile, options),
            [this](Result<std::optional<asp::fs::Path>, std::string> result) {
                if (result.isErr()) {
                    FLAlertLayer::create("GMD Import", result.unwrapErr().c_str(), "OK")->show();
                    return;
                }

                auto optPath = result.unwrap();
                if (!optPath.has_value()) return;

                std::filesystem::path path(optPath.value().c_str());
                auto importResult = importGmd(path);
                if (!importResult) {
                    FLAlertLayer::create("GMD Import", importResult.unwrapErr().c_str(), "OK")->show();
                    return;
                }

                auto scene = LevelBrowserLayer::scene(GJSearchObject::create(SearchType::MyLevels));
                CCDirector::get()->replaceScene(CCTransitionFade::create(0.5f, scene));
            }
        );
    }
};
