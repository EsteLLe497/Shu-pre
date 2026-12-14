#include "framework/main.h"
#include "ai/events/PerformanceEvaluator.h"
#include "graphics/renderer.h"
#include "heroine/HeroineConversation.h"
#include "heroine/Heroine.h"
#include "gameplay/Player.h"
#include "framework/manager.h"
#include "ai/dialogue/DialogueProtocol.h"
#include "framework/input.h"
#include "editor/ToonPanel.h"
#include "ai/speech/SpeechPlayback.h"
#include <fstream>
#include <locale>

HeroineConversation::HeroineConversation() = default;
HeroineConversation::~HeroineConversation() = default;

void HeroineConversation::Init()
{
    m_Layer = 1;
    loadConfig();
    m_status = u8"会話待機中。送信するまではOllamaへ接続しません。";
    m_session.reset(new AI::DialogueSession);
    m_speech.reset(new Speech::Playback(this));
    reloadProfiles();
}

void HeroineConversation::Uninit()
{
    m_speech.reset();
    m_session.reset();
    GameObject::Uninit();
}

bool HeroineConversation::ask(const std::string& text)
{
    if (m_eventPlayer.active()) { m_status = u8"固定会話中です。選択肢または「次へ」で進めてください。"; return false; }
    auto* heroine = Manager::GetGameObj<Heroine>();
    const auto* player = Manager::GetGameObj<Player>();
    if (!m_session || !heroine || !player) { m_status = u8"プレイヤーとヒロインが必要です。"; return false; }
    if (!syncProfile()) return false;
    AI::ProfilePrompt prompt;
    const auto budget = AI::HeroineProfiles::promptBudget(m_config.contextTokens);
    std::string error;
    if (!m_profile.prompt(text, budget, prompt, error)) { m_status = error; return false; }
    auto requestConfig = m_config;
    requestConfig.personality = prompt.text;
    m_promptStatus = u8"送信設定: " + std::to_string(prompt.text.size()) + " / " + std::to_string(budget)
        + u8" bytes・詳細 " + std::to_string(prompt.selected.size()) + u8"項目・予算外 " + std::to_string(prompt.omitted) + u8"項目";
    AI::DialogueContext context;
    context.playerDistance = (heroine->GetPosition() - player->GetPosition()).lenght();
    context.heroineMoving = heroine->movement().state() == HeroineMovement::State::moving;
    if (!m_session->submit(text, context, requestConfig))
    {
        m_status = u8"送信できません。処理中、入力内容、モデル設定を確認してください。";
        return false;
    }
    heroine->gesture().useConversation();
    if (m_speech) m_speech->stop();
    m_subtitleSeconds = 0;
    m_cancelling = false;
    m_waitingReply = true;
    m_lines.push_back({ false, text });
    if (m_lines.size() > 12) m_lines.erase(m_lines.begin());
    m_status = u8"返答を考えています。ゲームの更新は続けます。";
    return true;
}

void HeroineConversation::Update()
{
    if (m_session && !syncProfile()) return;
    m_subtitleSeconds = std::max(0.0f, m_subtitleSeconds - Manager::animationDeltaSeconds());
    if (m_speech)
    {
        const auto tick = m_speech->update();
        if (tick == Speech::Playback::Tick::started || tick == Speech::Playback::Tick::fallback) beginSubtitlePlayback();
        if (m_speech->synchronized())
        {
            m_subtitleDuration = m_speech->duration();
            m_subtitleSeconds = std::max(0.0f, m_subtitleDuration - m_speech->elapsed());
        }
    }
    if (!m_session) return;
    updateEventTriggers();
    AI::DialogueResult result;
    if (m_session->poll(result))
    {
        m_waitingReply = false;
        m_status = AI::statusText(result.code);
        if (result.httpStatus && result.code != AI::DialogueCode::success) m_status += " (HTTP " + std::to_string(result.httpStatus) + ")";
        m_lastElapsed = result.elapsedSeconds;
        if (!result.dialogue.empty())
        {
            m_emotion = result.emotion;
            m_gesture = result.gesture;
            m_subtitle = result.dialogue;
            showSubtitle();
            m_lines.push_back({ true, result.dialogue });
            if (m_lines.size() > 12) m_lines.erase(m_lines.begin());
        }
    }
    if (m_cancelling && !busy()) { m_cancelling = false; m_status = AI::statusText(AI::DialogueCode::cancelled); }
    if (auto* heroine = Manager::GetGameObj<Heroine>())
    {
        const bool speaking = voiceSynchronized() ? m_speech->playing() : subtitleVisible();
        const auto phase = m_waitingReply || (m_speech && m_speech->waiting()) ? HeroineExpression::Phase::thinking
            : speaking ? HeroineExpression::Phase::speaking : HeroineExpression::Phase::idle;
        heroine->lookAt().dialogueGaze = Dialogue::Gaze::player;
        const auto* node = m_eventPlayer.node();
        if (speaking && node && m_subtitleSeconds > 0)
        {
            const int ms = static_cast<int>(std::lround(subtitleElapsed() * 1000));
            const auto perf = Dialogue::evaluatePerformance(*node, ms, heroine->expression(), heroine->gesture());
            heroine->setLayers(node->layers.sample(ms, static_cast<int>(std::lround(m_subtitleDuration * 1000))));
            m_emotion = perf.emotion;
            m_gesture = perf.gesture;
            heroine->lookAt().dialogueGaze = perf.gaze;
        }
        else
        {
            heroine->setLayers({});
            heroine->gesture().setTimelineDriven(false);
            heroine->expression().setConversation(phase, m_emotion);
        }
        if (m_speech) heroine->setSpeechMouth(m_speech->mouth(Manager::animationDeltaSeconds()));
        if (!speaking) heroine->gesture().stopDialogue();
    }
}

void HeroineConversation::cancel()
{
    if (m_eventPlayer.active()) { cancelEvent(); return; }
    if (m_speech) m_speech->stop();
    if (m_session) m_session->cancel();
    m_cancelling = true;
    m_waitingReply = false;
    m_subtitleSeconds = 0;
    m_status = u8"通信を中止しています。";
}

void HeroineConversation::clear()
{
    cancelEvent();
    if (m_speech) m_speech->stop();
    if (m_session) m_session->clear();
    m_cancelling = false;
    m_waitingReply = false;
    m_lines.clear(); m_subtitle.clear(); m_subtitleSeconds = 0; m_subtitleDuration = 0;
    m_emotion = HeroineEmotion::neutral;
    m_gesture = HeroineGestureKind::none;
    m_status = u8"会話履歴を消去しました。";
}

void HeroineConversation::showSubtitle()
{
    m_subtitleSeconds = 0;
    if (m_speech && m_speech->speak(m_subtitle)) return;
    beginSubtitlePlayback();
}

void HeroineConversation::beginSubtitlePlayback()
{
    m_subtitleDuration = m_subtitleSeconds = 6.0f;
    if (auto* heroine = Manager::GetGameObj<Heroine>())
    {
        if (!heroine->gesturesReady()) m_gesturePlaybackStatus = u8"仕草未適用: 頭のボーンがありません。";
        else if (!heroine->gesture().enabled) m_gesturePlaybackStatus = u8"仕草未適用: F3の仕草が無効です。";
        else if (!heroine->gesture().playDialogue(m_gesture)) m_gesturePlaybackStatus = u8"仕草未適用: 手動再生が優先されています。";
        else m_gesturePlaybackStatus = m_gesture == HeroineGestureKind::none ? u8"直前の再生: 仕草なし" : u8"直前の再生: 仕草を開始しました。";
    }
}

void HeroineConversation::setSubtitleDuration(float seconds)
{
    if (voiceSynchronized() || (m_speech && m_speech->waiting())) return;
    const float elapsed = subtitleElapsed();
    m_subtitleDuration = std::max(1.0f, seconds);
    m_subtitleSeconds = std::max(0.0f, m_subtitleDuration - elapsed);
}

bool HeroineConversation::loadConfig()
{
    std::ifstream input("asset/ai/ollama.cfg");
    input.imbue(std::locale::classic());
    const bool loaded = m_config.read(input);
    m_status = loaded ? u8"Ollama設定を読み込みました。" : u8"有効なOllama設定がありません。現在の設定を使用します。";
    return loaded;
}

bool HeroineConversation::saveConfig()
{
    if (!m_config.valid()) { m_status = u8"モデル名・設定値が不正です。"; return false; }
    char temporary[MAX_PATH]{};
    if (!GetTempFileNameA("asset/ai", "ai", 0, temporary)) { m_status = u8"保存先を確認してください。"; return false; }
    std::ofstream output(temporary);
    output.imbue(std::locale::classic()); m_config.write(output); output.close();
    const bool saved = output && MoveFileExA(temporary, "asset/ai/ollama.cfg", MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!saved) DeleteFileA(temporary);
    m_status = saved ? u8"Ollama設定を保存しました。" : u8"Ollama設定を保存できませんでした。";
    return saved;
}

bool HeroineConversation::activateProfile(const AI::HeroineProfile& profile, bool force)
{
    if (!m_session) return false;
    if (!force && m_profile.id == profile.id) return true;
    const bool changed = m_profile.id != profile.id;
    if (!m_profile.id.empty())
    {
        m_profileHistories[m_profile.id] = m_session->history();
        m_profileLines[m_profile.id] = m_lines;
    }
    if (!m_session->replaceHistory(m_profileHistories[profile.id])) return false;
    if (changed) m_lines = m_profileLines[profile.id];
    m_profile = profile;
    cancelEvent();
    if (m_speech) m_speech->load(profile.id);
    if (changed || !m_progressLoaded)
    {
        m_eventProgress = {};
        std::string error;
        m_progressLoaded = Dialogue::loadProgress(eventFolder() + "/../events.local.json", m_eventProgress, error);
        m_eventStatus = m_progressLoaded ? u8"イベント進行記録を読込" : u8"進行記録の読込失敗（本番開始を停止）: " + error;
    }
    reloadEvents();
    m_subtitle.clear(); m_subtitleSeconds = m_subtitleDuration = 0;
    m_waitingReply = m_cancelling = false;
    m_emotion = HeroineEmotion::neutral; m_gesture = HeroineGestureKind::none;
    m_promptStatus.clear();
    m_gesturePlaybackStatus.clear();
    m_lastElapsed = 0;
    if (auto* heroine = Manager::GetGameObj<Heroine>()) heroine->gesture().stopDialogue();
    m_profileStatus = u8"人格: " + m_profile.displayName + " (" + m_profile.id + ")";
    m_status = u8"人格設定を反映しました。会話履歴はヒロインごとに分かれます。";
    return true;
}

bool HeroineConversation::syncProfile(bool force)
{
    if (!m_automaticProfile) return !m_profile.id.empty();
    const auto* heroine = Manager::GetGameObj<Heroine>();
    if (!heroine) return false;
    if (!force && !m_profile.id.empty() && m_profileModelPath == heroine->modelPath()) return true;
    for (const auto& profile : m_profiles)
        if (profile.matchesModel(heroine->modelPath()))
        {
            if (!activateProfile(profile, force)) return false;
            m_profileModelPath = heroine->modelPath();
            return true;
        }
    // Do not let a previous heroine answer on behalf of an unmapped model.
    if (m_waitingReply) { m_session->cancel(); m_waitingReply = false; }
    cancelEvent();
    if (m_speech) m_speech->stop();
    m_subtitle.clear(); m_subtitleSeconds = m_subtitleDuration = 0;
    m_profileStatus = u8"対応する有効な人格設定がありません。設定を再読込するか、手動で人格を選んでください。";
    m_status = m_profileStatus;
    if (auto* actor = Manager::GetGameObj<Heroine>())
    {
        actor->gesture().stopDialogue();
        actor->expression().setConversation(HeroineExpression::Phase::idle);
    }
    return false;
}

bool HeroineConversation::reloadProfiles()
{
    std::vector<AI::HeroineProfile> profiles;
    std::string errors;
    for (const auto& id : AI::HeroineProfiles::list())
    {
        AI::HeroineProfile profile;
        std::string error;
        if (AI::HeroineProfiles::load(id, profile, error)) profiles.push_back(std::move(profile));
        else errors += id + ": " + error + "\n";
    }
    m_profiles = std::move(profiles);
    const bool loaded = m_automaticProfile ? syncProfile(true) : selectProfile(m_profile.id);
    if (!errors.empty()) m_profileStatus += "\n" + errors;
    return loaded;
}

bool HeroineConversation::selectProfile(const std::string& id)
{
    for (const auto& profile : m_profiles)
        if (profile.id == id)
        {
            if (!activateProfile(profile, true)) return false;
            m_automaticProfile = false;
            return true;
        }
    m_profileStatus = u8"指定した人格設定が見つかりません。";
    return false;
}

void HeroineConversation::setAutomaticProfile(bool value)
{
    m_automaticProfile = value;
    if (value) syncProfile(true);
}

std::string HeroineConversation::eventFolder() const { return "asset/ai/heroines/" + m_profile.id + "/dialogues"; }

bool HeroineConversation::reloadEvents()
{
    cancelEvent(); m_eventInside.clear();
    std::string error;
    m_events = Dialogue::loadEvents(eventFolder(), error);
    if (!error.empty()) m_eventStatus = u8"イベント読込: " + error;
    else if (m_progressLoaded) m_eventStatus = u8"イベント読込: " + std::to_string(m_events.size()) + u8"件";
    return error.empty();
}

bool HeroineConversation::saveEvent(const Dialogue::Event& event)
{
    std::string error;
    if (!Dialogue::saveEvent(eventFolder(), event, error)) { m_eventStatus = u8"保存失敗: " + error; return false; }
    reloadEvents(); m_eventStatus = u8"イベントを保存しました: " + event.title; return true;
}

bool HeroineConversation::saveEventProgress()
{
    std::string error;
    if (!m_progressLoaded || !Dialogue::saveProgress(eventFolder() + "/../events.local.json", m_eventProgress, error))
    {
        m_eventStatus = u8"進行記録を保存できません。終了すると変更が失われる場合があります: " + error; return false;
    }
    return true;
}

std::string HeroineConversation::eventBlocked(const Dialogue::Event& event) const
{
    if (!m_progressLoaded) return u8"進行記録の読込に失敗しています";
    return m_eventPlayer.blocked(event, m_eventProgress, Dialogue::now());
}

bool HeroineConversation::startEvent(const Dialogue::Event& event, bool preview)
{
    if (m_profile.id.empty() || (!preview && !m_progressLoaded)) return false;
    if (!m_eventPlayer.start(event, m_eventProgress, Dialogue::now(), preview))
    {
        m_eventStatus = eventBlocked(event);
        std::string error; if (!Dialogue::validate(event, error)) m_eventStatus = error;
        return false;
    }
    // Invalidate queued/ready AI results as well as the in-flight request.
    if (m_session) m_session->cancel();
    m_waitingReply = m_cancelling = false;
    m_eventStatus = preview ? u8"プレビュー中（条件を無視・記録とAI履歴は変更しません）" : u8"固定会話中: " + event.title;
    if (!preview) saveEventProgress();
    showEventNode(); return true;
}

bool HeroineConversation::triggerEvent(const std::string& trigger)
{
    if (m_eventPlayer.active() || busy() || !m_progressLoaded) return false;
    // Unplayed main events take precedence over completed events' revisit lines.
    for (bool revisit : { false, true }) for (const auto& event : m_events)
    {
        auto record = m_eventProgress.events.find(event.id);
        const bool isRevisit = event.repeat == "once" && record != m_eventProgress.events.end() && record->second.completed;
        if (isRevisit != revisit || event.trigger != trigger || !eventBlocked(event).empty()) continue;
        if (trigger == "talk")
        {
            const auto* heroine = Manager::GetGameObj<Heroine>(); const auto* player = Manager::GetGameObj<Player>();
            if (!heroine || !player || (heroine->GetPosition() - player->GetPosition()).lenght() > event.radius) continue;
        }
        return startEvent(event);
    }
    m_eventStatus = u8"開始できるイベントがありません（条件・距離・待ち時間を確認）。"; return false;
}

void HeroineConversation::showEventNode()
{
    const auto* node = m_eventPlayer.node(); if (!node) return;
    const auto initial = Dialogue::sample(*node, 0);
    m_emotion = initial.emotion; m_gesture = initial.gesture; m_subtitle = node->text;
    if (auto* heroine = Manager::GetGameObj<Heroine>())
    {
        heroine->lookAt().dialogueGaze = Dialogue::Gaze::player;
        heroine->setLayers({});
        heroine->gesture().useConversation(); heroine->expression().useConversation();
    }
    if (!node->voice.empty() && m_speech && m_speech->playRecording(node->voice))
    {
        beginSubtitlePlayback();
        m_subtitleDuration = m_subtitleSeconds = m_speech->duration();
    }
    else
    {
        if (!node->voice.empty() && m_speech && m_speech->config.enabled)
            m_eventStatus = u8"固定WAVを再生できないため通常の読み上げを使用します。 " + node->voice;
        showSubtitle();
    }
    if (!m_eventPlayer.preview()) { m_lines.push_back({ true, node->text }); if (m_lines.size() > 12) m_lines.erase(m_lines.begin()); }
}

void HeroineConversation::advanceEvent(int choice)
{
    if (!m_eventPlayer.active()) return;
    if (voiceBusy()) { m_eventStatus = u8"読み上げ中です。終了を待つか、音声をスキップしてください。"; return; }
    const bool preview = m_eventPlayer.preview();
    std::string choiceText;
    const auto* node = m_eventPlayer.node();
    if (node && choice >= 0 && static_cast<size_t>(choice) < node->choices.size()) choiceText = node->choices[choice].text;
    if (!m_eventPlayer.advance(m_eventProgress, Dialogue::now(), choice)) { m_eventStatus = u8"進行失敗。選択肢またはフラグ数の上限を確認してください。"; return; }
    if (!preview && !choiceText.empty()) { m_lines.push_back({ false, choiceText }); if (m_lines.size() > 12) m_lines.erase(m_lines.begin()); }
    if (m_eventPlayer.active()) showEventNode();
    else
    {
        m_subtitleSeconds = 0;
        m_eventStatus = preview ? u8"プレビュー終了。記録は変更していません。" : u8"固定会話を終了しました。自由会話へ戻れます。";
        if (!preview)
        {
            saveEventProgress();
            if (m_session)
            {
                auto history = m_session->history();
                for (const auto& turn : m_eventPlayer.turns())
                    if (AI::validInput(turn.first) && AI::validDialogue(turn.second)) history.push_back({ turn.first, turn.second });
                if (history.size() > 4) history.erase(history.begin(), history.end() - 4);
                m_session->replaceHistory(history);
            }
        }
    }
}

void HeroineConversation::cancelEvent()
{
    if (m_eventPlayer.active())
        if (auto* heroine = Manager::GetGameObj<Heroine>()) heroine->setLayers({});
    if (m_eventPlayer.active() && m_speech) m_speech->stop();
    if (m_eventPlayer.active()) { m_eventPlayer.cancel(); m_subtitleSeconds = 0; m_eventStatus = u8"固定会話を中断。完了・選択結果は確定していません。"; }
}

bool HeroineConversation::subtitleVisible() const
{
    return !(m_speech && m_speech->waiting()) && (m_subtitleSeconds > 0 || m_eventPlayer.active()) && !m_subtitle.empty();
}
bool HeroineConversation::voiceSynchronized() const { return m_speech && m_speech->synchronized(); }
bool HeroineConversation::voiceBusy() const { return m_speech && m_speech->busy(); }
float HeroineConversation::subtitlePageTime(float textDuration) const
{
    return voiceSynchronized() ? m_speech->elapsed() / std::max(0.01f,m_speech->duration()) * textDuration : subtitleElapsed();
}
void HeroineConversation::skipVoice()
{
    if (!m_speech) return;
    const bool waiting = m_speech->waiting(); m_speech->skip();
    if (waiting) beginSubtitlePlayback();
}
void HeroineConversation::pauseVoice(bool paused) { if (m_speech) m_speech->pause(paused); }

bool HeroineConversation::resetEventRecord(const std::string& id)
{
    if (m_eventPlayer.active() || !m_progressLoaded) return false;
    m_eventPlayer.resetRecord(m_eventProgress, id);
    m_eventStatus = u8"選択イベントの開始・完了記録をリセットしました。共有フラグは維持しています。";
    return saveEventProgress();
}

bool HeroineConversation::setEventFlag(const std::string& id, bool value)
{
    if (m_eventPlayer.active() || !m_progressLoaded || !Dialogue::validId(id) || (!m_eventProgress.flags.count(id) && m_eventProgress.flags.size() >= 128)) return false;
    m_eventProgress.flags[id] = value; return saveEventProgress();
}

void HeroineConversation::updateEventTriggers()
{
    if (Input::GetKeyTrigger('E')) triggerEvent("talk");
    const auto* player = Manager::GetGameObj<Player>(); if (!player) return;
    for (const auto& event : m_events) if (event.trigger == "enter")
    {
        const bool inside = (player->GetPosition() - Vector3{ event.x, event.y, event.z }).lenght() <= event.radius;
        const bool entered = inside && !m_eventInside[event.id]; m_eventInside[event.id] = inside;
        if (entered && !ToonPanel::isOpen() && !busy() && !m_eventPlayer.active() && eventBlocked(event).empty()) startEvent(event);
    }
}
