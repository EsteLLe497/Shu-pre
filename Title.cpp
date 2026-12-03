#include "Title.h"
#include "main.h"
#include "manager.h"
#include "renderer.h"
#include "Polygon2D.h"
#include "input.h"
#include "Game.h"
#include "GameObject.h"

void Title::Init()
{

	// タイトル画像を描画先の全体に表示する。 担当:ozawa souma  日付:2026/12/01
	Manager::AddGameObj<Polygon2D>()->Init(0.0f, 0.0f, renderWidth(), renderHeight(), L"asset\\bill_board\\tora.png");
}


void Title::Uninit()
{

}

void Title::Update()
{
	if (Input::GetKeyTrigger(VK_RETURN))
	{
		Manager::ChangeScene<Game>(3.0f);
	}
}

void Title::Draw()
{

}