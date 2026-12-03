#include "scenes/Result.h"
#include "framework/main.h"
#include "framework/manager.h"
#include "graphics/renderer.h"
#include "graphics/Polygon2D.h"
#include "framework/input.h"
#include "title/Title.h"

#include "framework/GameObject.h"

void Result::Init()
{

	// リザルト画像を描画先の全体に表示する。 担当:ozawa souma  日付:2026/12/01
	Manager::AddGameObj<Polygon2D>()->Init(0.0f, 0.0f, renderWidth(), renderHeight(), L"asset\\texture\\result.png");
}


void Result::Uninit()
{

}

void Result::Update()
{
	if (Input::GetKeyTrigger(VK_RETURN))
	{
		Manager::ChangeScene<Title>(3.0f);
	}
}

void Result::Draw()
{

}