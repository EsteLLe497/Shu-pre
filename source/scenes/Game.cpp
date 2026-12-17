#include "scenes/Game.h"

#include "framework/main.h"
#include "framework/manager.h"
#include "graphics/renderer.h"
#include "graphics/Polygon2D.h"
#include "graphics/effects/Particle.h"
#include "gameplay/Camera.h"
//#include "field.h"
#include "world/MeshField.h"
#include "gameplay/Player.h"
#include "heroine/Heroine.h"
#include "heroine/HeroineConversation.h"
#include "audio/SceneAudio.h"
#include "editor/SceneEditor.h"
#include "graphics/toon/ToonPreset.h"
#include "world/Tree.h"
#include "world/Grass.h"
#include "gameplay/Box.h"
#include "world/SkyDome.h"
#include "framework/input.h"

#include "framework/GameObject.h"


std::pair<Player*, MeshField*> Game::createWorld()
{


	Manager::AddGameObj<Camera>();
	//Manager::AddGameObj<field>();
	MeshField* terrain = Manager::AddGameObj<MeshField>();
	Manager::AddGameObj<SkyDome>()->enableWeather();

	Player* player = Manager::AddGameObj<Player>();
	// 外観を読み込み、開始時は標準の三人称カメラを使う。
	auto* heroine = Manager::AddGameObj<Heroine>();
	ToonPreset::loadAppearance(heroine->toonSettings());
    Manager::AddGameObj<HeroineConversation>();

    return { player, terrain };
}

void Game::Init()
{
    const auto world = createWorld();
    SceneAudio::init();
    SceneEditor::init(*world.first, *world.second);
    // 一人称の開始方向をマップに保存されたプレイヤーの向きに合わせる。
    Manager::GetGameObj<Camera>()->orbitSettings().yaw = world.first->GetRotation().y;
}


void Game::Uninit()
{
    SceneEditor::shutdown();
    SceneAudio::shutdown();
}

void Game::Update()
{
	SceneEditor::updatePhysics(Manager::animationDeltaSeconds());
}

void Game::Draw()
{

}
