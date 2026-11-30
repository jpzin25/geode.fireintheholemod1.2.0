#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <chrono>
#include <cmath>
#include <vector>

using namespace geode::prelude;

// =====================================================================
//  BALANCE - edit these numbers to change the shop
// =====================================================================
namespace fire {
	// Turbo (cost doubles and gain doubles every purchase)
	//   buy 1: 50 clicks -> +2 clicks/s, buy 2: 100 -> +4, buy 3: 200 -> +8 ...
	constexpr int64_t TURBO_BASE_COST = 50;
	constexpr int64_t TURBO_BASE_GAIN = 2;
	constexpr int TURBO_MAX_LEVEL = 30;

	// Auto Clicker (+1 click/s each, price grows by +50 every purchase)
	constexpr int64_t AUTO_BASE_COST = 100;
	constexpr int64_t AUTO_COST_STEP = 50;
	constexpr int64_t AUTO_GAIN = 1;
	constexpr int AUTO_MAX_LEVEL = 60;

	// Super Click (cost doubles every purchase; every level adds more clicks per click)
	//   level 0 = 1 per click, level 1 = 3 per click, level 2 = 5 per click ...
	constexpr int64_t SUPER_BASE_COST = 50;
	constexpr int64_t SUPER_GAIN_PER_LEVEL = 2;
	constexpr int SUPER_MAX_LEVEL = 35;

	// Song Unlocker (one time purchase, unlocks the Song tab)
	constexpr int64_t SONG_UNLOCK_COST = 5000000;

	// Rebirth: always the same price (1T), max 5. Resets clicks, Turbo, Auto Clicker, Super Click.
	// (The Song unlock, the chosen SFX and the achievements are kept.)
	constexpr int64_t REBIRTH_COST = 1000000000000LL;
	constexpr int REBIRTH_MAX = 5;

	// ----- saved data -----
	inline int64_t getCount() { return Mod::get()->getSavedValue<int64_t>("fire-count", 0); }
	inline void setCount(int64_t v) { Mod::get()->setSavedValue<int64_t>("fire-count", v); }
	inline int64_t getTotal() { return Mod::get()->getSavedValue<int64_t>("total-earned", 0); }
	inline void setTotal(int64_t v) { Mod::get()->setSavedValue<int64_t>("total-earned", v); }
	inline int64_t getManualClicks() { return Mod::get()->getSavedValue<int64_t>("manual-clicks", 0); }
	inline void setManualClicks(int64_t v) { Mod::get()->setSavedValue<int64_t>("manual-clicks", v); }
	inline int getTurbo() { return static_cast<int>(Mod::get()->getSavedValue<int64_t>("turbo-level", 0)); }
	inline void setTurbo(int v) { Mod::get()->setSavedValue<int64_t>("turbo-level", v); }
	inline int getAuto() { return static_cast<int>(Mod::get()->getSavedValue<int64_t>("auto-level", 0)); }
	inline void setAuto(int v) { Mod::get()->setSavedValue<int64_t>("auto-level", v); }
	inline int getSuper() { return static_cast<int>(Mod::get()->getSavedValue<int64_t>("super-level", 0)); }
	inline void setSuper(int v) { Mod::get()->setSavedValue<int64_t>("super-level", v); }
	inline int getRebirths() { return static_cast<int>(Mod::get()->getSavedValue<int64_t>("rebirths", 0)); }
	inline void setRebirths(int v) { Mod::get()->setSavedValue<int64_t>("rebirths", v); }
	inline bool isSongUnlocked() { return Mod::get()->getSavedValue<bool>("song-unlocked", false); }
	inline void setSongUnlocked(bool v) { Mod::get()->setSavedValue<bool>("song-unlocked", v); }
	inline int getSongId() { return static_cast<int>(Mod::get()->getSavedValue<int64_t>("song-id", 0)); }
	inline void setSongId(int v) { Mod::get()->setSavedValue<int64_t>("song-id", v); }

	// add clicks (also counts for the lifetime total used by achievements)
	inline void addClicks(int64_t n) {
		setCount(getCount() + n);
		setTotal(getTotal() + n);
	}

	// ----- prices / values -----
	inline int64_t turboCost(int lvl) { return TURBO_BASE_COST << lvl; }
	inline int64_t turboGain(int lvl) { return TURBO_BASE_GAIN << lvl; }
	inline int64_t autoCost(int lvl) { return AUTO_BASE_COST + AUTO_COST_STEP * lvl; }
	inline int64_t superCost(int lvl) { return SUPER_BASE_COST << lvl; }
	inline int64_t clickValue() { return 1 + SUPER_GAIN_PER_LEVEL * getSuper(); }

	inline int64_t clicksPerSecond() {
		int64_t total = 0;
		for (int i = 0; i < getTurbo(); i++) total += turboGain(i);
		total += static_cast<int64_t>(getAuto()) * AUTO_GAIN;
		return total;
	}

	// 1234567 -> "1,234,567"
	inline std::string formatNumber(int64_t n) {
		std::string s = std::to_string(n);
		std::string out;
		int count = 0;
		for (int i = static_cast<int>(s.size()) - 1; i >= 0; i--) {
			out.insert(out.begin(), s[i]);
			if (++count % 3 == 0 && i > 0 && s[i - 1] != '-') out.insert(out.begin(), ',');
		}
		return out;
	}

	// 1000000000000 -> "1T", 1500000 -> "1.5M"
	inline std::string abbreviate(int64_t n) {
		char const* suffix[] = { "", "K", "M", "B", "T" };
		double v = static_cast<double>(n);
		int i = 0;
		while (v >= 1000.0 && i < 4) { v /= 1000.0; i++; }
		if (std::floor(v) == v) return fmt::format("{:.0f}{}", v, suffix[i]);
		return fmt::format("{:.1f}{}", v, suffix[i]);
	}

	// ----- SFX by ID -----
	inline bool sfxReady(int id) {
		return MusicDownloadManager::sharedState()->isSFXDownloaded(id);
	}

	// Starts downloading the SFX (at most once every 8 seconds per ID).
	inline void requestSfx(int id) {
		static int lastId = -1;
		static std::chrono::steady_clock::time_point lastTime {};
		auto now = std::chrono::steady_clock::now();
		if (id == lastId && now - lastTime < std::chrono::seconds(8)) return;
		lastId = id;
		lastTime = now;
		auto mdm = MusicDownloadManager::sharedState();
		if (!mdm->isSFXDownloaded(id)) mdm->downloadSFX(id);
	}

	// Plays the click sound: the chosen SFX if the Song tab is unlocked, otherwise the explosion.
	inline void playClickSound() {
		if (!Mod::get()->getSettingValue<bool>("play-sound")) return;
		auto engine = FMODAudioEngine::sharedEngine();
		if (isSongUnlocked()) {
			int id = getSongId();
			if (id > 0) {
				if (sfxReady(id)) {
					engine->playEffect(MusicDownloadManager::sharedState()->pathForSFX(id));
					return;
				}
				requestSfx(id); // not downloaded yet: download it and use the explosion for now
			}
		}
		engine->playEffect("explode_11.ogg");
	}

	// =================================================================
	//  Achievements
	// =================================================================
	struct Achievement {
		char const* id;
		char const* name;
		char const* desc;
		bool (*check)();
	};

	inline std::vector<Achievement> const& achievements() {
		static std::vector<Achievement> const list = {
			{ "first-fire", "First Spark", "Click Fire in the hole once.", [] { return getManualClicks() >= 1; } },
			{ "hundred", "Warm Up", "Click 100 times.", [] { return getManualClicks() >= 100; } },
			{ "thousand", "Fire Starter", "Click 1,000 times.", [] { return getManualClicks() >= 1000; } },
			{ "ten-thousand", "Pyromaniac", "Click 10,000 times.", [] { return getManualClicks() >= 10000; } },
			{ "million", "Millionaire", "Earn 1 million clicks in total.", [] { return getTotal() >= 1000000LL; } },
			{ "billion", "Billionaire", "Earn 1 billion clicks in total.", [] { return getTotal() >= 1000000000LL; } },
			{ "trillion", "Trillionaire", "Earn 1 trillion clicks in total.", [] { return getTotal() >= 1000000000000LL; } },
			{ "turbo-1", "Turbo Time", "Buy your first Turbo.", [] { return getTurbo() >= 1; } },
			{ "turbo-max", "Full Throttle", "Max out the Turbo.", [] { return getTurbo() >= TURBO_MAX_LEVEL; } },
			{ "auto-10", "Lazy Clicker", "Get the Auto Clicker to level 10.", [] { return getAuto() >= 10; } },
			{ "auto-max", "Robot Army", "Max out the Auto Clicker.", [] { return getAuto() >= AUTO_MAX_LEVEL; } },
			{ "super-1", "Super!", "Buy your first Super Click.", [] { return getSuper() >= 1; } },
			{ "super-max", "Supersonic", "Max out the Super Click.", [] { return getSuper() >= SUPER_MAX_LEVEL; } },
			{ "song", "DJ Fire", "Buy the Song Unlocker.", [] { return isSongUnlocked(); } },
			{ "speed", "Speed Demon", "Reach 1,000 clicks per second.", [] { return clicksPerSecond() >= 1000; } },
			{ "rebirth-1", "Reborn", "Do your first Rebirth.", [] { return getRebirths() >= 1; } },
			{ "rebirth-max", "Immortal Phoenix", "Do all 5 Rebirths.", [] { return getRebirths() >= REBIRTH_MAX; } },
		};
		return list;
	}

	inline bool isAchUnlocked(char const* id) {
		return Mod::get()->getSavedValue<bool>(std::string("ach-") + id, false);
	}

	inline int unlockedCount() {
		int n = 0;
		for (auto const& a : achievements()) if (isAchUnlocked(a.id)) n++;
		return n;
	}

	// Unlocks (at most one per call, so the notifications don't pile up).
	inline void checkAchievements() {
		for (auto const& a : achievements()) {
			if (isAchUnlocked(a.id)) continue;
			if (a.check()) {
				Mod::get()->setSavedValue<bool>(std::string("ach-") + a.id, true);
				Notification::create(
					fmt::format("Achievement unlocked: {}", a.name).c_str(),
					NotificationIcon::Success
				)->show();
				return;
			}
		}
	}
}

// =====================================================================
//  Ticker: passive clicks every second, achievements, counter refresh
// =====================================================================
class FireTicker : public CCNode {
protected:
	CCLabelBMFont* m_label = nullptr;
	float m_second = 0.f;
	float m_achTimer = 0.f;
	int64_t m_shown = -1;

	bool init(CCLabelBMFont* label) {
		if (!CCNode::init()) return false;
		m_label = label;
		this->scheduleUpdate();
		return true;
	}

	void update(float dt) override {
		m_second += dt;
		while (m_second >= 1.f) {
			m_second -= 1.f;
			auto cps = fire::clicksPerSecond();
			if (cps > 0) fire::addClicks(cps);
		}

		m_achTimer += dt;
		if (m_achTimer >= .5f) {
			m_achTimer = 0.f;
			fire::checkAchievements();
		}

		auto c = fire::getCount();
		if (c != m_shown && m_label) {
			m_shown = c;
			m_label->setString(fire::formatNumber(c).c_str());
		}
	}

public:
	static FireTicker* create(CCLabelBMFont* label) {
		auto ret = new FireTicker();
		if (ret->init(label)) {
			ret->autorelease();
			return ret;
		}
		delete ret;
		return nullptr;
	}
};

// =====================================================================
//  Shop popup (3 tabs: Upgrades / Achievements / Song)
// =====================================================================
class ShopPopup : public geode::Popup {
protected:
	static constexpr float ROW_Y[4] = { 50.f, 6.f, -38.f, -82.f };
	static constexpr int ACH_PER_PAGE = 4;

	int m_tab = 0;
	int m_achPage = 0;
	int m_lastAchCount = -1;
	float m_timer = 0.f;

	// content of the current tab (removed when switching tabs)
	std::vector<CCNode*> m_dynamic;

	// always there
	CCLabelBMFont* m_headerLabel = nullptr;
	CCLabelBMFont* m_bottomLabel = nullptr;
	ButtonSprite* m_tabSprs[3] = { nullptr, nullptr, nullptr };
	CCLayerColor* m_tabLines[3] = { nullptr, nullptr, nullptr };
	CCMenuItemSpriteExtra* m_prevBtn = nullptr;
	CCMenuItemSpriteExtra* m_nextBtn = nullptr;

	// upgrades tab
	CCLabelBMFont* m_titles[4] = { nullptr, nullptr, nullptr, nullptr };
	CCLabelBMFont* m_descs[4] = { nullptr, nullptr, nullptr, nullptr };
	ButtonSprite* m_btns[4] = { nullptr, nullptr, nullptr, nullptr };

	// song tab
	TextInput* m_input = nullptr;
	CCLabelBMFont* m_songStatus = nullptr;

	// ---------- helpers ----------
	CCLabelBMFont* addLabel(char const* text, char const* font, float scale, CCPoint offset, CCPoint anchor = { .5f, .5f }) {
		auto label = CCLabelBMFont::create(text, font);
		label->setScale(scale);
		label->setAnchorPoint(anchor);
		m_mainLayer->addChildAtPosition(label, Anchor::Center, offset);
		m_dynamic.push_back(label);
		return label;
	}

	void addRowBg(CCPoint offset, ccColor4B color) {
		auto bg = CCLayerColor::create(color, 350.f, 40.f);
		bg->ignoreAnchorPointForPosition(false);
		bg->setAnchorPoint({ .5f, .5f });
		m_mainLayer->addChildAtPosition(bg, Anchor::Center, offset);
		m_dynamic.push_back(bg);
	}

	CCMenuItemSpriteExtra* addButton(CCNode* spr, SEL_MenuHandler callback, CCPoint offset) {
		auto item = CCMenuItemSpriteExtra::create(spr, this, callback);
		m_buttonMenu->addChildAtPosition(item, Anchor::Center, offset);
		m_dynamic.push_back(item);
		return item;
	}

	void clearContent() {
		for (auto node : m_dynamic) node->removeFromParent();
		m_dynamic.clear();
		for (int i = 0; i < 4; i++) {
			m_titles[i] = nullptr;
			m_descs[i] = nullptr;
			m_btns[i] = nullptr;
		}
		m_input = nullptr;
		m_songStatus = nullptr;
	}

	CCMenuItemSpriteExtra* makeArrow(bool right, SEL_MenuHandler callback, CCPoint offset) {
		CCNode* spr = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
		if (spr) {
			spr->setScale(.6f);
			if (right) static_cast<CCSprite*>(spr)->setFlipX(true);
		} else {
			auto fallback = ButtonSprite::create(right ? ">" : "<", "bigFont.fnt", "GJ_button_01.png", .8f);
			fallback->setScale(.6f);
			spr = fallback;
		}
		auto item = CCMenuItemSpriteExtra::create(spr, this, callback);
		m_buttonMenu->addChildAtPosition(item, Anchor::Center, offset);
		return item;
	}

	// ---------- setup ----------
	bool init() {
		if (!Popup::init(380.f, 290.f)) return false;

		auto title = CCLabelBMFont::create("Shop", "goldFont.fnt");
		title->setScale(.8f);
		m_mainLayer->addChildAtPosition(title, Anchor::Center, { 0.f, 127.f });

		// tabs
		char const* names[3] = { "Upgrades", "Achievements", "Song" };
		float xs[3] = { -125.f, 0.f, 125.f };
		for (int i = 0; i < 3; i++) {
			m_tabSprs[i] = ButtonSprite::create(names[i], "bigFont.fnt", "GJ_button_01.png", .8f);
			m_tabSprs[i]->setScale(.5f);
			auto item = CCMenuItemSpriteExtra::create(m_tabSprs[i], this, menu_selector(ShopPopup::onTab));
			item->setTag(i);
			m_buttonMenu->addChildAtPosition(item, Anchor::Center, { xs[i], 102.f });

			auto line = CCLayerColor::create({ 255, 215, 0, 255 }, 100.f, 3.f);
			line->ignoreAnchorPointForPosition(false);
			line->setAnchorPoint({ .5f, .5f });
			m_mainLayer->addChildAtPosition(line, Anchor::Center, { xs[i], 88.f });
			m_tabLines[i] = line;
		}

		m_headerLabel = CCLabelBMFont::create("", "bigFont.fnt");
		m_headerLabel->setScale(.5f);
		m_mainLayer->addChildAtPosition(m_headerLabel, Anchor::Center, { 0.f, 76.f });

		m_bottomLabel = CCLabelBMFont::create("", "chatFont.fnt");
		m_bottomLabel->setScale(.8f);
		m_mainLayer->addChildAtPosition(m_bottomLabel, Anchor::Center, { 0.f, -122.f });

		m_prevBtn = makeArrow(false, menu_selector(ShopPopup::onPrevPage), { -80.f, -122.f });
		m_nextBtn = makeArrow(true, menu_selector(ShopPopup::onNextPage), { 80.f, -122.f });

		this->selectTab(0);
		this->scheduleUpdate();
		return true;
	}

	void update(float dt) override {
		m_timer += dt;
		if (m_timer >= .2f) {
			m_timer = 0.f;
			this->refresh();
		}
	}

	// ---------- tabs ----------
	void selectTab(int tab) {
		if (tab == 2 && !fire::isSongUnlocked()) {
			Notification::create("Locked! Buy the Song Unlocker in Upgrades.", NotificationIcon::Error)->show();
			return;
		}
		m_tab = tab;
		clearContent();
		for (int i = 0; i < 3; i++) m_tabLines[i]->setVisible(i == tab);
		m_prevBtn->setVisible(tab == 1);
		m_nextBtn->setVisible(tab == 1);

		if (tab == 0) buildUpgrades();
		else if (tab == 1) { m_achPage = 0; buildAchievements(); }
		else buildSong();

		this->refresh();
	}

	void onTab(CCObject* sender) {
		this->selectTab(static_cast<CCNode*>(sender)->getTag());
	}

	// ---------- tab 1: upgrades ----------
	void buildUpgrades() {
		SEL_MenuHandler callbacks[4] = {
			menu_selector(ShopPopup::onBuyTurbo),
			menu_selector(ShopPopup::onBuyAuto),
			menu_selector(ShopPopup::onBuySuper),
			menu_selector(ShopPopup::onBuySong),
		};
		for (int i = 0; i < 4; i++) {
			float y = ROW_Y[i];
			addRowBg({ 0.f, y }, { 0, 0, 0, 90 });
			m_titles[i] = addLabel("", "goldFont.fnt", .55f, { -170.f, y + 9.f }, { 0.f, .5f });
			m_descs[i] = addLabel("", "chatFont.fnt", .6f, { -170.f, y - 9.f }, { 0.f, .5f });
			m_btns[i] = ButtonSprite::create("Buy", "bigFont.fnt", "GJ_button_01.png", .8f);
			m_btns[i]->setScale(.6f);
			addButton(m_btns[i], callbacks[i], { 135.f, y });
		}
	}

	void refreshUpgrades() {
		if (!m_titles[0]) return;

		int t = fire::getTurbo();
		m_titles[0]->setString(fmt::format("Turbo  (Lv. {}/{})", t, fire::TURBO_MAX_LEVEL).c_str());
		if (t >= fire::TURBO_MAX_LEVEL) {
			m_descs[0]->setString("MAX LEVEL");
			m_btns[0]->setString("MAX");
		} else {
			m_descs[0]->setString(fmt::format("+{} clicks per second", fire::formatNumber(fire::turboGain(t))).c_str());
			m_btns[0]->setString(fire::abbreviate(fire::turboCost(t)).c_str());
		}

		int a = fire::getAuto();
		m_titles[1]->setString(fmt::format("Auto Clicker  (Lv. {}/{})", a, fire::AUTO_MAX_LEVEL).c_str());
		if (a >= fire::AUTO_MAX_LEVEL) {
			m_descs[1]->setString("MAX LEVEL");
			m_btns[1]->setString("MAX");
		} else {
			m_descs[1]->setString(fmt::format("+{} click per second", fire::AUTO_GAIN).c_str());
			m_btns[1]->setString(fire::abbreviate(fire::autoCost(a)).c_str());
		}

		int s = fire::getSuper();
		m_titles[2]->setString(fmt::format("Super Click  (Lv. {}/{})", s, fire::SUPER_MAX_LEVEL).c_str());
		if (s >= fire::SUPER_MAX_LEVEL) {
			m_descs[2]->setString(fmt::format("MAX LEVEL - each click gives {}", fire::formatNumber(fire::clickValue())).c_str());
			m_btns[2]->setString("MAX");
		} else {
			m_descs[2]->setString(fmt::format(
				"Each click gives {} -> {}",
				fire::formatNumber(fire::clickValue()),
				fire::formatNumber(fire::clickValue() + fire::SUPER_GAIN_PER_LEVEL)
			).c_str());
			m_btns[2]->setString(fire::abbreviate(fire::superCost(s)).c_str());
		}

		m_titles[3]->setString("Song Unlocker");
		if (fire::isSongUnlocked()) {
			m_descs[3]->setString("Unlocked! Use the Song tab.");
			m_btns[3]->setString("OWNED");
		} else {
			m_descs[3]->setString("Unlocks the Song tab (custom click sound)");
			m_btns[3]->setString(fire::abbreviate(fire::SONG_UNLOCK_COST).c_str());
		}
	}

	void onBought() {
		FMODAudioEngine::sharedEngine()->playEffect("gold02.ogg");
		this->refresh();
	}

	void onNotEnough() {
		Notification::create("Not enough clicks!", NotificationIcon::Error)->show();
	}

	void onBuyTurbo(CCObject*) {
		int lvl = fire::getTurbo();
		if (lvl >= fire::TURBO_MAX_LEVEL) return;
		auto cost = fire::turboCost(lvl);
		if (fire::getCount() < cost) return this->onNotEnough();
		fire::setCount(fire::getCount() - cost);
		fire::setTurbo(lvl + 1);
		this->onBought();
	}

	void onBuyAuto(CCObject*) {
		int lvl = fire::getAuto();
		if (lvl >= fire::AUTO_MAX_LEVEL) return;
		auto cost = fire::autoCost(lvl);
		if (fire::getCount() < cost) return this->onNotEnough();
		fire::setCount(fire::getCount() - cost);
		fire::setAuto(lvl + 1);
		this->onBought();
	}

	void onBuySuper(CCObject*) {
		int lvl = fire::getSuper();
		if (lvl >= fire::SUPER_MAX_LEVEL) return;
		auto cost = fire::superCost(lvl);
		if (fire::getCount() < cost) return this->onNotEnough();
		fire::setCount(fire::getCount() - cost);
		fire::setSuper(lvl + 1);
		this->onBought();
	}

	void onBuySong(CCObject*) {
		if (fire::isSongUnlocked()) return;
		if (fire::getCount() < fire::SONG_UNLOCK_COST) return this->onNotEnough();
		fire::setCount(fire::getCount() - fire::SONG_UNLOCK_COST);
		fire::setSongUnlocked(true);
		Notification::create("Song tab unlocked!", NotificationIcon::Success)->show();
		this->onBought();
	}

	// ---------- tab 2: achievements ----------
	int achPages() {
		int n = static_cast<int>(fire::achievements().size());
		return std::max(1, (n + ACH_PER_PAGE - 1) / ACH_PER_PAGE);
	}

	void buildAchievements() {
		clearContent();
		auto const& list = fire::achievements();
		m_achPage = std::clamp(m_achPage, 0, achPages() - 1);
		m_lastAchCount = fire::unlockedCount();

		for (int i = 0; i < ACH_PER_PAGE; i++) {
			size_t idx = static_cast<size_t>(m_achPage * ACH_PER_PAGE + i);
			if (idx >= list.size()) break;
			auto const& a = list[idx];
			bool done = fire::isAchUnlocked(a.id);
			float y = ROW_Y[i];

			addRowBg({ 0.f, y }, done ? ccColor4B { 0, 140, 0, 110 } : ccColor4B { 0, 0, 0, 90 });

			auto icon = CCSprite::createWithSpriteFrameName(done ? "GJ_completesIcon_001.png" : "GJ_lock_001.png");
			if (icon) {
				icon->setScale(.55f);
				m_mainLayer->addChildAtPosition(icon, Anchor::Center, { -160.f, y });
				m_dynamic.push_back(icon);
			}
			addLabel(a.name, "goldFont.fnt", .55f, { -135.f, y + 9.f }, { 0.f, .5f });
			addLabel(a.desc, "chatFont.fnt", .6f, { -135.f, y - 9.f }, { 0.f, .5f });
		}
	}

	void onPrevPage(CCObject*) {
		if (m_achPage > 0) { m_achPage--; buildAchievements(); refresh(); }
	}

	void onNextPage(CCObject*) {
		if (m_achPage < achPages() - 1) { m_achPage++; buildAchievements(); refresh(); }
	}

	// ---------- tab 3: song ----------
	void buildSong() {
		addLabel("Custom click sound", "goldFont.fnt", .7f, { 0.f, 52.f });
		addLabel("Type a SFX ID from the Geometry Dash SFX library.", "chatFont.fnt", .65f, { 0.f, 28.f });
		addLabel("It plays every time you click Fire in the hole!", "chatFont.fnt", .65f, { 0.f, 14.f });

		m_input = TextInput::create(130.f, "SFX ID", "bigFont.fnt");
		m_input->setFilter("0123456789");
		m_input->setMaxCharCount(9);
		if (fire::getSongId() > 0) m_input->setString(std::to_string(fire::getSongId()));
		m_mainLayer->addChildAtPosition(m_input, Anchor::Center, { -85.f, -22.f });
		m_dynamic.push_back(m_input);

		auto setSpr = ButtonSprite::create("Set", "bigFont.fnt", "GJ_button_01.png", .8f);
		setSpr->setScale(.6f);
		addButton(setSpr, menu_selector(ShopPopup::onSetSong), { 5.f, -22.f });

		auto testSpr = ButtonSprite::create("Test", "bigFont.fnt", "GJ_button_01.png", .8f);
		testSpr->setScale(.6f);
		addButton(testSpr, menu_selector(ShopPopup::onTestSong), { 60.f, -22.f });

		auto defSpr = ButtonSprite::create("Default", "bigFont.fnt", "GJ_button_01.png", .8f);
		defSpr->setScale(.6f);
		addButton(defSpr, menu_selector(ShopPopup::onDefaultSong), { 130.f, -22.f });

		m_songStatus = addLabel("", "chatFont.fnt", .75f, { 0.f, -62.f });
	}

	void refreshSong() {
		if (!m_songStatus) return;
		int id = fire::getSongId();
		if (id > 0) {
			m_songStatus->setString(fmt::format(
				"Current: SFX ID {} {}", id, fire::sfxReady(id) ? "(ready)" : "(not downloaded yet)"
			).c_str());
		} else {
			m_songStatus->setString("Current: default explosion sound");
		}
	}

	// Reads the ID from the input box (0 if empty/invalid).
	int readInputId() {
		if (!m_input) return 0;
		std::string text = m_input->getString();
		if (text.empty()) return 0;
		try {
			long long v = std::stoll(text);
			if (v > 0 && v <= 999999999LL) return static_cast<int>(v);
		} catch (...) {}
		return 0;
	}

	void onSetSong(CCObject*) {
		int id = readInputId();
		if (id <= 0) {
			Notification::create("Type a valid SFX ID first!", NotificationIcon::Error)->show();
			return;
		}
		fire::setSongId(id);
		if (fire::sfxReady(id)) {
			Notification::create(fmt::format("SFX ID {} saved!", id).c_str(), NotificationIcon::Success)->show();
		} else {
			fire::requestSfx(id);
			Notification::create(fmt::format("SFX ID {} saved. Downloading...", id).c_str(), NotificationIcon::Loading)->show();
		}
		this->refresh();
	}

	void onTestSong(CCObject*) {
		int id = readInputId();
		if (id <= 0) id = fire::getSongId();
		if (id <= 0) {
			Notification::create("Type a SFX ID first!", NotificationIcon::Error)->show();
			return;
		}
		if (fire::sfxReady(id)) {
			FMODAudioEngine::sharedEngine()->playEffect(MusicDownloadManager::sharedState()->pathForSFX(id));
		} else {
			fire::requestSfx(id);
			Notification::create("Downloading the SFX... try Test again in a few seconds.", NotificationIcon::Loading)->show();
		}
	}

	void onDefaultSong(CCObject*) {
		fire::setSongId(0);
		if (m_input) m_input->setString("");
		Notification::create("Back to the default explosion sound.", NotificationIcon::Success)->show();
		this->refresh();
	}

	// ---------- refresh ----------
	void refresh() {
		if (m_tab == 1) {
			m_headerLabel->setString(fmt::format(
				"Achievements: {} / {}", fire::unlockedCount(), fire::achievements().size()
			).c_str());
		} else {
			m_headerLabel->setString(fmt::format("Clicks: {}", fire::formatNumber(fire::getCount())).c_str());
		}

		m_tabSprs[2]->setString(fire::isSongUnlocked() ? "Song" : "Locked");

		if (m_tab == 0) {
			m_bottomLabel->setString(fmt::format(
				"Total: {} clicks per second", fire::formatNumber(fire::clicksPerSecond())
			).c_str());
			refreshUpgrades();
		} else if (m_tab == 1) {
			m_bottomLabel->setString(fmt::format("Page {} / {}", m_achPage + 1, achPages()).c_str());
			if (m_lastAchCount != fire::unlockedCount()) buildAchievements();
		} else {
			m_bottomLabel->setString("Tip: the SFX downloads by itself the first time.");
			refreshSong();
		}
	}

public:
	static ShopPopup* create() {
		auto ret = new ShopPopup();
		if (ret->init()) {
			ret->autorelease();
			return ret;
		}
		delete ret;
		return nullptr;
	}
};

// =====================================================================
//  Rebirth popup
// =====================================================================
class RebirthPopup : public geode::Popup {
protected:
	CCLabelBMFont* m_countLabel = nullptr;
	CCLabelBMFont* m_clicksLabel = nullptr;
	ButtonSprite* m_btn = nullptr;
	float m_timer = 0.f;

	CCLabelBMFont* addLabel(char const* text, char const* font, float scale, CCPoint offset) {
		auto label = CCLabelBMFont::create(text, font);
		label->setScale(scale);
		m_mainLayer->addChildAtPosition(label, Anchor::Center, offset);
		return label;
	}

	bool init() {
		if (!Popup::init(340.f, 220.f)) return false;

		addLabel("Rebirth", "goldFont.fnt", .9f, { 0.f, 88.f });
		m_countLabel = addLabel("", "bigFont.fnt", .7f, { 0.f, 52.f });
		m_clicksLabel = addLabel("", "chatFont.fnt", .9f, { 0.f, 22.f });
		addLabel("Resets ALL your clicks and upgrades to 0.", "chatFont.fnt", .7f, { 0.f, 2.f });
		addLabel("Your Song unlock and achievements stay.", "chatFont.fnt", .6f, { 0.f, -12.f });

		m_btn = ButtonSprite::create("Rebirth", "bigFont.fnt", "GJ_button_01.png", .8f);
		m_btn->setScale(.85f);
		auto item = CCMenuItemSpriteExtra::create(m_btn, this, menu_selector(RebirthPopup::onRebirth));
		m_buttonMenu->addChildAtPosition(item, Anchor::Center, { 0.f, -55.f });

		this->refresh();
		this->scheduleUpdate();
		return true;
	}

	void update(float dt) override {
		m_timer += dt;
		if (m_timer >= .2f) {
			m_timer = 0.f;
			this->refresh();
		}
	}

	void refresh() {
		int r = fire::getRebirths();
		m_countLabel->setString(fmt::format("Rebirths: {} / {}", r, fire::REBIRTH_MAX).c_str());
		m_clicksLabel->setString(fmt::format("Clicks: {}", fire::formatNumber(fire::getCount())).c_str());
		if (r >= fire::REBIRTH_MAX) {
			m_btn->setString("MAX");
		} else {
			m_btn->setString(fmt::format("Rebirth ({})", fire::abbreviate(fire::REBIRTH_COST)).c_str());
		}
	}

	void onRebirth(CCObject*) {
		if (fire::getRebirths() >= fire::REBIRTH_MAX) return;
		if (fire::getCount() < fire::REBIRTH_COST) {
			Notification::create(
				fmt::format("You need {} clicks!", fire::abbreviate(fire::REBIRTH_COST)).c_str(),
				NotificationIcon::Error
			)->show();
			return;
		}

		createQuickPopup(
			"Rebirth",
			"Are you sure? This <cr>resets all your clicks and upgrades</c> to 0.",
			"Cancel", "Rebirth",
			[this](FLAlertLayer*, bool confirmed) {
				if (!confirmed) return;
				if (fire::getRebirths() >= fire::REBIRTH_MAX) return;
				if (fire::getCount() < fire::REBIRTH_COST) return;

				fire::setRebirths(fire::getRebirths() + 1);
				fire::setCount(0);
				fire::setTurbo(0);
				fire::setAuto(0);
				fire::setSuper(0);

				FMODAudioEngine::sharedEngine()->playEffect("levelComplete01.ogg");
				this->refresh();
			}
		);
	}

public:
	static RebirthPopup* create() {
		auto ret = new RebirthPopup();
		if (ret->init()) {
			ret->autorelease();
			return ret;
		}
		delete ret;
		return nullptr;
	}
};

// =====================================================================
//  Main menu
// =====================================================================
class $modify(FireMenuLayer, MenuLayer) {
	struct Fields {
		CCLabelBMFont* m_counterLabel = nullptr;
	};

	// Position of a node, converted to this layer's coordinates.
	static CCPoint posInLayer(CCNode* layer, CCNode* node) {
		auto world = node->getParent()->convertToWorldSpace(node->getPosition());
		return layer->convertToNodeSpace(world);
	}

	bool init() {
		if (!MenuLayer::init()) return false;

		auto winSize = CCDirector::get()->getWinSize();

		// ---------------- Fire in the hole (above the daily chest, 70x70) ----------------
		constexpr float FIRE_SIZE = 70.f;
		CCPoint pos = { winSize.width - 60.f, winSize.height - 120.f };

		CCNode* chest = nullptr;
		if (auto rightMenu = this->getChildByID("right-side-menu")) {
			chest = rightMenu->getChildByID("daily-chest-button");
		}
		if (!chest) chest = this->getChildByIDRecursive("daily-chest-button");

		if (chest && chest->getParent()) {
			auto local = posInLayer(this, chest);
		pos = CCPoint(local.x, local.y + chest->getContentSize().height * 0.5f + FIRE_SIZE * 0.5f + 10.f);

		}

		pos.x = std::clamp(pos.x, FIRE_SIZE * 0.5f + 5.f, winSize.width - FIRE_SIZE * 0.5f - 5.f);
		pos.y = std::clamp(pos.y, 60.f, winSize.height - FIRE_SIZE * 0.5f - 30.f);

		CCNode* btnSpr = CCSprite::create("fire-in-the-hole.png"_spr);
		if (btnSpr) {
			// the image is square, so this makes it exactly 70x70
			btnSpr->setScale(FIRE_SIZE / btnSpr->getContentSize().width);
		} else {
			auto fallback = ButtonSprite::create("Fire in the hole!", "bigFont.fnt", "GJ_button_06.png", .6f);
			fallback->setScale(.7f);
			btnSpr = fallback;
		}
		auto btn = CCMenuItemSpriteExtra::create(
			btnSpr, this, menu_selector(FireMenuLayer::onFireInTheHole)
		);
		btn->setID("fire-in-the-hole-button"_spr);

		auto menu = CCMenu::create();
		menu->setID("fire-in-the-hole-menu"_spr);
		menu->setPosition(pos);
		menu->addChild(btn);
		btn->setPosition({ 0.f, 0.f });
		this->addChild(menu, 100);

		// Counter above the image
		auto label = CCLabelBMFont::create(fire::formatNumber(fire::getCount()).c_str(), "goldFont.fnt");
		label->setScale(.8f);
		label->setPosition({ pos.x, pos.y + FIRE_SIZE * 0.5f + 12.f });
		label->setID("fire-in-the-hole-counter"_spr);
		this->addChild(label, 100);
		m_fields->m_counterLabel = label;

		// Passive income + achievements + counter refresh
		this->addChild(FireTicker::create(label));

		// ---------------- Bottom bar buttons (like Globed / Mega Hack) ----------------
		auto makeBarButton = [this](CCSprite* icon, char const* fallbackText, SEL_MenuHandler callback) {
			CCNode* spr = icon;
			if (icon) {
				icon->setScale(52.f / icon->getContentSize().height);
			} else {
				auto fallback = ButtonSprite::create(fallbackText, "bigFont.fnt", "GJ_button_01.png", .6f);
				fallback->setScale(.8f);
				spr = fallback;
			}
			return CCMenuItemSpriteExtra::create(spr, this, callback);
		};

		auto shopBtn = makeBarButton(
			CCSprite::create("shop-icon.png"_spr), "Shop", menu_selector(FireMenuLayer::onOpenShop)
		);
		shopBtn->setID("shop-button"_spr);

		auto rebirthBtn = makeBarButton(
			CCSprite::create("rebirth-icon.png"_spr), "Rebirth", menu_selector(FireMenuLayer::onOpenRebirth)
		);
		rebirthBtn->setID("rebirth-button"_spr);

		if (auto bottomMenu = this->getChildByID("bottom-menu")) {
			bottomMenu->addChild(shopBtn);
			bottomMenu->addChild(rebirthBtn);
			bottomMenu->updateLayout();
		} else {
			// Fallback if the bottom bar can't be found: own little menu, bottom left.
			auto barMenu = CCMenu::create();
			barMenu->setPosition({ 0.f, 0.f });
			shopBtn->setPosition({ 40.f, 90.f });
			rebirthBtn->setPosition({ 100.f, 90.f });
			barMenu->addChild(shopBtn);
			barMenu->addChild(rebirthBtn);
			this->addChild(barMenu, 100);
		}

		return true;
	}

	void onFireInTheHole(CCObject*) {
		// Super Click: one click can give many clicks
		fire::addClicks(fire::clickValue());
		fire::setManualClicks(fire::getManualClicks() + 1);

		if (m_fields->m_counterLabel) {
			auto label = m_fields->m_counterLabel;
			label->setString(fire::formatNumber(fire::getCount()).c_str());
			label->stopAllActions();
			label->setScale(.8f);
			label->runAction(CCSequence::create(
				CCScaleTo::create(.05f, 1.05f),
				CCScaleTo::create(.10f, .8f),
				nullptr
			));
		}

		fire::playClickSound();
	}

	void onOpenShop(CCObject*) {
		if (auto popup = ShopPopup::create()) {
			popup->m_scene = this;
			popup->show();
		}
	}

	void onOpenRebirth(CCObject*) {
		if (auto popup = RebirthPopup::create()) {
			popup->m_scene = this;
			popup->show();
		}
	}
};
