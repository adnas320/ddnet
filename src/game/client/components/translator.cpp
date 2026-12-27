#include "translator.h"

#include <base/str.h>

#include <engine/client.h>
#include <engine/console.h>
#include <engine/external/json-parser/json.h>
#include <engine/shared/config.h>
#include <engine/shared/protocol.h>

#include <game/client/gameclient.h>

#include <algorithm>

static const int MAX_ACTIVE = 4;
static const size_t MAX_QUEUE = 24;
static const size_t MAX_CACHE = 400;
static const size_t MAX_SAY_TRANSLATE = 16; // more pending own messages are sent untranslated
static const size_t MAX_SAY_QUEUE = 64;
static const float SAY_INTERVAL = 1.0f; // same spacing as the chat's own send queue

static bool HasLetters(const char *pStr)
{
	const char *p = pStr;
	while(*p)
	{
		const int Code = str_utf8_decode(&p);
		// symbols and emoji are not text to translate
		if((Code >= 0x2000 && Code <= 0x2BFF) || Code == 0xFE0F || Code >= 0x1F000)
			continue;
		if(Code > 0x40 && !(Code >= 0x5B && Code <= 0x60) && !(Code >= 0x7B && Code <= 0x7F))
			return true;
	}
	return false;
}

// whether the text has Cyrillic letters
static bool HasCyrillic(const char *pStr)
{
	const char *p = pStr;
	while(*p)
	{
		const int Code = str_utf8_decode(&p);
		if(Code >= 0x400 && Code <= 0x4FF)
			return true;
	}
	return false;
}

// languages which are written in Cyrillic, there the text may already be in the target language
static bool IsCyrillicLanguage(const char *pLang)
{
	for(const char *pCode : {"ru", "uk", "be", "bg", "sr", "mk", "kk", "ky", "mn", "tg"})
		if(str_comp_nocase_num(pLang, pCode, 2) == 0)
			return true;
	return false;
}

// Replaces the slang of players by words which the translation services understand: they read "софт" as
// ordinary software, so "у него софт" would lose its meaning.
static std::string ExpandSlang(const std::string &Text)
{
	static const char *const s_aaWords[][2] = {
		{"софтер", "читер"},
		{"софтера", "читера"},
		{"софтеры", "читеры"},
		{"софт", "чит"},
		{"софта", "чита"},
		{"софтом", "читом"},
		{"софту", "читу"},
		{"софте", "чите"},
		{"софты", "читы"},
		{"софтами", "читами"},
		{"софтов", "читов"},
	};
	std::string Result;
	const char *p = Text.c_str();
	while(*p)
	{
		const char *pStart = p;
		int Code = str_utf8_decode(&p);
		if(Code < 0x400 || Code > 0x4FF)
		{
			Result.append(pStart, p);
			continue;
		}
		// the whole Cyrillic word
		const char *pEnd = p;
		while(*pEnd)
		{
			const char *pNext = pEnd;
			Code = str_utf8_decode(&pNext);
			if(Code < 0x400 || Code > 0x4FF)
				break;
			pEnd = pNext;
		}
		const std::string Word(pStart, pEnd);
		const char *pReplace = nullptr;
		for(const auto &aWord : s_aaWords)
			if(str_utf8_comp_nocase(Word.c_str(), aWord[0]) == 0)
				pReplace = aWord[1];
		Result += pReplace ? pReplace : Word.c_str();
		p = pEnd;
	}
	return Result;
}

void CTranslator::OnConsoleInit()
{
	Console()->Register("tr_say", "s[lang] r[text]", CFGFLAG_CLIENT, ConTrSay, this, "Translate the text into the language (en, de, ru...) and send it to the chat");
}

void CTranslator::ConTrSay(IConsole::IResult *pResult, void *pUserData)
{
	static_cast<CTranslator *>(pUserData)->Translate(pResult->GetString(1), pResult->GetString(0), true, "", 0);
}

void CTranslator::OnReset()
{
	for(SJob &Job : m_vActive)
		for(auto &Req : Job.m_vReqs)
			Req.second->Abort();
	m_vActive.clear();
	m_Queue.clear();
	if(!m_SayQueue.empty())
		for(auto &Req : m_SayQueue.front().m_vReqs)
			Req.second->Abort();
	m_SayQueue.clear();
}

void CTranslator::RequestChat(int ClientId, const char *pText)
{
	if(!g_Config.m_ClTranslate || ClientId < 0 || ClientId >= MAX_CLIENTS)
		return;
	if(ClientId == GameClient()->m_Snap.m_LocalClientId && !g_Config.m_ClTranslateOwn)
		return;
	if(str_length(pText) < 2 || pText[0] == '/' || !HasLetters(pText))
		return;

	Translate(pText, g_Config.m_ClTranslateLang, false, GameClient()->m_aClients[ClientId].m_aName);
}

void CTranslator::Translate(const char *pText, const char *pTarget, bool Say, const char *pName, int Team)
{
	SJob Job;
	Job.m_Team = Team;
	Job.m_Text = pText;
	Job.m_Target = pTarget[0] ? pTarget : "ru";
	Job.m_Say = Say;
	Job.m_Name = pName;
	// own Russian text stays Russian for the services, also when it is full of English names of clients
	if(Say && HasCyrillic(pText) && !IsCyrillicLanguage(Job.m_Target.c_str()))
	{
		Job.m_Source = "ru";
		Job.m_Query = ExpandSlang(Job.m_Text);
	}
	else
		Job.m_Query = Job.m_Text;
	Job.m_Service = Usable(0, Client()->LocalTime()) ? 0 : m_Preferred;

	// the same text was already translated: no request needed
	const auto It = m_Cache.find(Job.m_Target + "|" + Job.m_Text);
	if(It != m_Cache.end())
	{
		Job.m_Result = It->second;
		Job.m_Ready = true;
	}
	if(Say)
	{
		QueueSay(std::move(Job));
		return;
	}
	// delivered from OnRender: showing it here would put it above the original line
	if(m_Queue.size() >= MAX_QUEUE)
		m_Queue.pop_front();
	m_Queue.push_back(std::move(Job));
}

void CTranslator::QueueSay(SJob &&Job)
{
	if(m_SayQueue.size() >= MAX_SAY_QUEUE)
	{
		GameClient()->m_Chat.Echo("[Перевод] очередь отправки переполнена, сообщение не отправлено");
		return;
	}
	if(!Job.m_Ready && m_SayQueue.size() >= MAX_SAY_TRANSLATE)
	{
		Job.m_Result = Job.m_Text;
		Job.m_Ready = true;
	}
	m_SayQueue.push_back(std::move(Job));
}

namespace
{
	enum EKind
	{
		KIND_GTX, // Google: [[["перевод","оригинал"],...],null,"язык"]
		KIND_CHROMEEX, // Google (расширение Chrome): {"sentences":[{"trans":..}],"src":"en"} или [["перевод","en"]]
		KIND_LINGVA, // {"translation":..}
		KIND_SIMPLY, // {"translated-text":..}
		KIND_LIBRE, // POST json -> {"translatedText":..}
		KIND_GEMINI, // Gemini API, нужен ключ
	};
	struct SService
	{
		EKind m_Kind;
		const char *m_pHost;
	};
	// Много независимых сервисов: если один не отвечает, берётся следующий.
	const SService gs_aServices[] = {
		{KIND_GEMINI, "generativelanguage.googleapis.com"},
		{KIND_GTX, "translate.googleapis.com"},
		{KIND_CHROMEEX, "clients5.google.com"},
		{KIND_GTX, "translate.google.com"},
		{KIND_GTX, "translate.google.com.ua"},
		{KIND_GTX, "translate.google.ru"},
		{KIND_LINGVA, "lingva.ml"},
		{KIND_LINGVA, "lingva.thedaviddelta.com"},
		{KIND_LINGVA, "translate.plausibility.cloud"},
		{KIND_LINGVA, "lingva.garudalinux.org"},
		{KIND_LINGVA, "lingva.lunar.icu"},
		{KIND_SIMPLY, "simplytranslate.org"},
		{KIND_SIMPLY, "simplytranslate.pussthecat.org"},
		{KIND_SIMPLY, "st.tokhmi.xyz"},
		{KIND_LIBRE, "lt.vern.cc"},
		{KIND_LIBRE, "translate.terraprint.co"},
		{KIND_LIBRE, "libretranslate.de"},
	};
} // namespace
static const int NUM_SERVICES_TOTAL = (int)(sizeof(gs_aServices) / sizeof(gs_aServices[0]));

// Gemini используется только если включён и есть ключ; после ошибки ненадолго пропускается (лимит, сеть)
bool CTranslator::Usable(int Index, float Now) const
{
	if(gs_aServices[Index % NUM_SERVICES_TOTAL].m_Kind != KIND_GEMINI)
		return true;
	return g_Config.m_ClTranslateGemini && g_Config.m_ClTranslateGeminiKey[0] != '\0' && Now >= m_GeminiSkipUntil;
}

static void JsonEscape(const char *pIn, char *pOut, size_t Size)
{
	size_t o = 0;
	for(; *pIn && o + 8 < Size; pIn++)
	{
		const unsigned char c = *pIn;
		if(c == '"' || c == '\\')
		{
			pOut[o++] = '\\';
			pOut[o++] = c;
		}
		else if(c == '\n' || c == '\r' || c == '\t')
			pOut[o++] = ' ';
		else if(c < 0x20)
			continue;
		else
			pOut[o++] = c;
	}
	pOut[o] = '\0';
}

void CTranslator::Start(SJob &Job)
{
	const SService &Service = gs_aServices[Job.m_Service % NUM_SERVICES_TOTAL];
	std::shared_ptr<IHttpRequest> pReq;
	char aEscaped[2048];
	if(Job.m_Query.empty())
		Job.m_Query = Job.m_Text;
	EscapeUrl(aEscaped, Job.m_Query.c_str());
	const char *pSource = Job.m_Source.c_str();
	char aLang[32];
	EscapeUrl(aLang, Job.m_Target.c_str());
	char aUrl[2700];
	switch(Service.m_Kind)
	{
	case KIND_GTX:
		str_format(aUrl, sizeof(aUrl), "https://%s/translate_a/single?client=gtx&sl=%s&tl=%s&dt=t&q=%s", Service.m_pHost, pSource, aLang, aEscaped);
		break;
	case KIND_CHROMEEX:
		str_format(aUrl, sizeof(aUrl), "https://%s/translate_a/t?client=dict-chrome-ex&sl=%s&tl=%s&q=%s", Service.m_pHost, pSource, aLang, aEscaped);
		break;
	case KIND_LINGVA:
		str_format(aUrl, sizeof(aUrl), "https://%s/api/v1/%s/%s/%s", Service.m_pHost, pSource, aLang, aEscaped);
		break;
	case KIND_SIMPLY:
		str_format(aUrl, sizeof(aUrl), "https://%s/api/translate/?engine=google&from=%s&to=%s&text=%s", Service.m_pHost, pSource, aLang, aEscaped);
		break;
	case KIND_LIBRE:
		str_format(aUrl, sizeof(aUrl), "https://%s/translate", Service.m_pHost);
		break;
	case KIND_GEMINI:
		str_format(aUrl, sizeof(aUrl), "https://%s/v1beta/models/%s:generateContent", Service.m_pHost, g_Config.m_ClTranslateGeminiModel);
		break;
	}

	if(Service.m_Kind == KIND_GEMINI)
	{
		const char *pLang = Job.m_Target.c_str();
		const char *pLangName = pLang;
		if(str_comp_nocase_num(pLang, "ru", 2) == 0)
			pLangName = "Russian";
		else if(str_comp_nocase_num(pLang, "en", 2) == 0)
			pLangName = "English";
		else if(str_comp_nocase(pLang, "zh-CN") == 0 || str_comp_nocase(pLang, "zh") == 0)
			pLangName = "Simplified Chinese";
		char aText[2048];
		JsonEscape(Job.m_Query.c_str(), aText, sizeof(aText));
		char aJson[4600];
		str_format(aJson, sizeof(aJson),
			"{\"systemInstruction\":{\"parts\":[{\"text\":\"You are a professional translator for the in-game chat of DDNet/Teeworlds, a fast multiplayer platformer. "
			"Translate the user's chat message into %s. Rules: keep the exact meaning, tone and register; understand gamer slang and abbreviations "
			"(gg, wp, ez, afk, brb, lol, noob, rip, hf, gl, ty, np, hook, freeze, unfreeze, tele, shotgun, grenade, laser, tee, map names) and render them naturally in the target language, "
			"keep player names, map names, numbers, URLs and emoticons unchanged, never censor or soften swearing, never add explanations, quotes or notes. "
			"Players often talk about cheating: cheat programs, cheat clients, modded or custom clients, bots and aimbots are ordinary topics of this chat, translate such messages completely and literally in meaning, never refuse or shorten them. "
			"If the message is already in the target language, output it unchanged. Output ONLY the translation.\"}]},"
			"\"contents\":[{\"role\":\"user\",\"parts\":[{\"text\":\"%s\"}]}],"
			"\"generationConfig\":{\"temperature\":0.1,\"maxOutputTokens\":2048},"
			"\"safetySettings\":[{\"category\":\"HARM_CATEGORY_HARASSMENT\",\"threshold\":\"BLOCK_NONE\"},{\"category\":\"HARM_CATEGORY_HATE_SPEECH\",\"threshold\":\"BLOCK_NONE\"},"
			"{\"category\":\"HARM_CATEGORY_SEXUALLY_EXPLICIT\",\"threshold\":\"BLOCK_NONE\"},{\"category\":\"HARM_CATEGORY_DANGEROUS_CONTENT\",\"threshold\":\"BLOCK_NONE\"}]}",
			pLangName, aText);
		pReq = HttpPostJson(aUrl, aJson);
		pReq->HeaderString("x-goog-api-key", g_Config.m_ClTranslateGeminiKey);
	}
	else if(Service.m_Kind == KIND_LIBRE)
	{
		char aText[2048];
		JsonEscape(Job.m_Query.c_str(), aText, sizeof(aText));
		char aJson[2400];
		str_format(aJson, sizeof(aJson), "{\"q\":\"%s\",\"source\":\"%s\",\"target\":\"%s\",\"format\":\"text\"}", aText, pSource, Job.m_Target.c_str());
		pReq = HttpPostJson(aUrl, aJson);
	}
	else
		pReq = HttpGet(aUrl);
	pReq->WriteToMemory();
	pReq->Timeout(CTimeout{2500, Service.m_Kind == KIND_GEMINI ? 7000 : 4500, 0, 0});
	pReq->MaxResponseSize(256 * 1024);
	pReq->LogProgress(HTTPLOG::NONE);
	Http()->Run(pReq);
	Job.m_vReqs.emplace_back(Job.m_Service % NUM_SERVICES_TOTAL, pReq);
	Job.m_Started++;
}

bool CTranslator::Parse(int Service, const IHttpRequest &Req, std::string &Result, std::string &Detected) const
{
	json_value *pRoot = Req.ResultJson();
	if(!pRoot)
		return false;
	bool Ok = false;
	Result.clear();
	Detected.clear();
	switch(gs_aServices[Service % NUM_SERVICES_TOTAL].m_Kind)
	{
	case KIND_GTX:
		if(pRoot->type == json_array && pRoot->u.array.length > 0 && (*pRoot)[0].type == json_array)
		{
			const json_value &Parts = (*pRoot)[0];
			for(unsigned i = 0; i < Parts.u.array.length; i++)
			{
				const json_value &Part = Parts[i];
				if(Part.type == json_array && Part.u.array.length > 0 && Part[0].type == json_string)
					Result += Part[0].u.string.ptr;
			}
			if(pRoot->u.array.length > 2 && (*pRoot)[2].type == json_string)
				Detected = (*pRoot)[2].u.string.ptr;
			Ok = !Result.empty();
		}
		break;
	case KIND_CHROMEEX:
		if(pRoot->type == json_object)
		{
			const json_value &Sentences = (*pRoot)["sentences"];
			if(Sentences.type == json_array)
				for(unsigned i = 0; i < Sentences.u.array.length; i++)
					if(Sentences[i].type == json_object && Sentences[i]["trans"].type == json_string)
						Result += Sentences[i]["trans"].u.string.ptr;
			if((*pRoot)["src"].type == json_string)
				Detected = (*pRoot)["src"].u.string.ptr;
		}
		else if(pRoot->type == json_array && pRoot->u.array.length > 0)
		{
			const json_value &First = (*pRoot)[0];
			if(First.type == json_string)
				Result = First.u.string.ptr;
			else if(First.type == json_array && First.u.array.length > 0 && First[0].type == json_string)
			{
				Result = First[0].u.string.ptr;
				if(First.u.array.length > 1 && First[1].type == json_string)
					Detected = First[1].u.string.ptr;
			}
		}
		Ok = !Result.empty();
		break;
	case KIND_LINGVA:
		if(pRoot->type == json_object && (*pRoot)["translation"].type == json_string)
		{
			Result = (*pRoot)["translation"].u.string.ptr;
			Ok = !Result.empty();
		}
		break;
	case KIND_SIMPLY:
		if(pRoot->type == json_object && (*pRoot)["translated-text"].type == json_string)
		{
			Result = (*pRoot)["translated-text"].u.string.ptr;
			if((*pRoot)["source_language"].type == json_string)
				Detected = (*pRoot)["source_language"].u.string.ptr;
			Ok = !Result.empty();
		}
		break;
	case KIND_LIBRE:
		if(pRoot->type == json_object && (*pRoot)["translatedText"].type == json_string)
		{
			Result = (*pRoot)["translatedText"].u.string.ptr;
			Ok = !Result.empty();
		}
		break;
	case KIND_GEMINI:
		if(pRoot->type == json_object && (*pRoot)["candidates"].type == json_array && (*pRoot)["candidates"].u.array.length > 0)
		{
			const json_value &Candidate = (*pRoot)["candidates"][0];
			// cut off or blocked answers are not a translation
			const json_value &Finish = Candidate["finishReason"];
			if(Finish.type != json_string || str_comp(Finish.u.string.ptr, "STOP") != 0)
				break;
			const json_value &Content = Candidate["content"];
			if(Content.type == json_object && Content["parts"].type == json_array)
				for(unsigned i = 0; i < Content["parts"].u.array.length; i++)
					if(Content["parts"][i].type == json_object && Content["parts"][i]["text"].type == json_string)
						Result += Content["parts"][i]["text"].u.string.ptr;
			Ok = !Result.empty();
		}
		break;
	}
	json_value_free(pRoot);
	if(Ok)
	{
		// a chat message is a single line without control characters
		str_sanitize_cc(Result.data());
		const size_t First = Result.find_first_not_of(' ');
		if(First == std::string::npos)
			return false;
		Result = Result.substr(First, Result.find_last_not_of(' ') - First + 1);
	}
	return Ok;
}

void CTranslator::Deliver(const SJob &Job)
{
	// same language or nothing changed: there is nothing to show
	if(str_comp_nocase(Job.m_Result.c_str(), Job.m_Text.c_str()) == 0)
		return;
	char aBuf[1024];
	if(Job.m_Name.empty())
		str_format(aBuf, sizeof(aBuf), "[Перевод] %s", Job.m_Result.c_str());
	else
		str_format(aBuf, sizeof(aBuf), "[Перевод] %s: %s", Job.m_Name.c_str(), Job.m_Result.c_str());
	GameClient()->m_Chat.Echo(aBuf);
}

bool CTranslator::Advance(SJob &Job, float Now)
{
	int Running = 0;

	// первый удачный ответ побеждает, остальные запросы отменяются
	for(size_t r = 0; r < Job.m_vReqs.size();)
	{
		const int Service = Job.m_vReqs[r].first;
		const std::shared_ptr<IHttpRequest> pReq = Job.m_vReqs[r].second;
		const EHttpState State = pReq->State();
		if(State == EHttpState::QUEUED || State == EHttpState::RUNNING)
		{
			Running++;
			r++;
			continue;
		}
		std::string Result, Detected;
		if(State == EHttpState::DONE && Parse(Service, *pReq, Result, Detected))
		{
			if(gs_aServices[Service].m_Kind != KIND_GEMINI)
				m_Preferred = Service;
			// already in the target language: keep the original exactly as written
			if(Job.m_Source == "auto" && !Detected.empty() && str_comp_nocase_num(Detected.c_str(), Job.m_Target.c_str(), 2) == 0)
				Result = Job.m_Text;
			if(m_Cache.size() >= MAX_CACHE)
				m_Cache.clear();
			m_Cache[Job.m_Target + "|" + Job.m_Text] = Result;
			Job.m_Result = std::move(Result);
			for(auto &Req : Job.m_vReqs)
				Req.second->Abort();
			Job.m_vReqs.clear();
			return true;
		}
		// ошибка этого сервиса: запоминаем причину
		char aErr[128];
		str_format(aErr, sizeof(aErr), "%s: %s (HTTP %d); ", gs_aServices[Service].m_pHost, State == EHttpState::DONE ? "неверный ответ" : "нет соединения", pReq->StatusCode());
		if(Job.m_Errors.size() < 700)
			Job.m_Errors += aErr;
		if(gs_aServices[Service].m_Kind == KIND_GEMINI)
			m_GeminiSkipUntil = Now + 45.0f;
		Job.m_vReqs.erase(Job.m_vReqs.begin() + r);
	}

	// следующий сервис запускается, если предыдущих нет или они отвечают слишком долго (гонка сервисов)
	const bool TimeLeft = Now < Job.m_Deadline && Job.m_Started < NUM_SERVICES_TOTAL * 2;
	if(TimeLeft && (Running == 0 || (Now - Job.m_LastStart > 1.2f && Running < 3)))
	{
		do
		{
			Job.m_Service = (Job.m_Service + 1) % NUM_SERVICES_TOTAL;
		} while(!Usable(Job.m_Service, Now));
		Start(Job);
		Job.m_LastStart = Now;
		return false;
	}
	if(Running > 0 && Now < Job.m_Deadline)
		return false;

	// сдаёмся: причину пишем в консоль (F1)
	for(auto &Req : Job.m_vReqs)
		Req.second->Abort();
	Job.m_vReqs.clear();
	char aMsg[900];
	str_format(aMsg, sizeof(aMsg), "Не удалось перевести: %s", Job.m_Errors.c_str());
	Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "translator", aMsg);
	Job.m_Result.clear();
	return true;
}

void CTranslator::UpdateSayQueue(float Now)
{
	if(m_SayQueue.empty())
		return;
	SJob &Job = m_SayQueue.front();
	if(!Job.m_Ready)
	{
		if(Job.m_Started == 0)
		{
			Job.m_Deadline = Now + 6.0f;
			Job.m_LastStart = Now;
			Start(Job);
			return;
		}
		Job.m_Ready = Advance(Job, Now);
		if(!Job.m_Ready)
			return;
	}
	if(Client()->State() != IClient::STATE_ONLINE || Now - m_LastSay < SAY_INTERVAL)
		return;

	// a failed or unusable translation never replaces what was written: send the original
	const bool CanSend = !Job.m_Result.empty() && Job.m_Result[0] != '/';
	std::string Text = CanSend ? Job.m_Result : Job.m_Text;
	std::string Rest;
	// a translation which does not fit into one message is sent in parts, nothing is cut off
	if(CanSend && Text.size() >= MAX_CHAT_LENGTH)
	{
		size_t Cut = Text.rfind(' ', MAX_CHAT_LENGTH - 1);
		if(Cut == std::string::npos || Cut == 0)
		{
			Cut = MAX_CHAT_LENGTH - 1;
			while(Cut > 0 && ((unsigned char)Text[Cut] & 0xC0) == 0x80)
				Cut--;
		}
		Rest = Text.substr(Text[Cut] == ' ' ? Cut + 1 : Cut);
		Text.resize(Cut);
	}
	GameClient()->m_Chat.SendChatRaw(Job.m_Team, Text.c_str());
	m_LastSay = Now;
	if(!Rest.empty() && Rest[0] != '/')
		Job.m_Result = std::move(Rest);
	else
		m_SayQueue.pop_front();
}

void CTranslator::OnRender()
{
	const float Now = Client()->LocalTime();

	UpdateSayQueue(Now);

	for(size_t i = 0; i < m_vActive.size();)
	{
		SJob &Job = m_vActive[i];
		if(!Advance(Job, Now))
		{
			i++;
			continue;
		}
		if(!Job.m_Result.empty())
			Deliver(Job);
		else if(Now - m_LastErrorEcho > 30.0f)
		{
			m_LastErrorEcho = Now;
			GameClient()->m_Chat.Echo("[Перевод] сервисы не отвечают, подробности в консоли (F1)");
		}
		m_vActive.erase(m_vActive.begin() + i);
	}

	while(!m_Queue.empty() && (int)m_vActive.size() < MAX_ACTIVE)
	{
		SJob Job = std::move(m_Queue.front());
		m_Queue.pop_front();
		if(Job.m_Ready)
		{
			Deliver(Job);
			continue;
		}
		Job.m_Deadline = Now + 12.0f;
		Job.m_LastStart = Now;
		Start(Job);
		m_vActive.push_back(std::move(Job));
	}
}

bool CTranslator::SendTranslated(int Team, const char *pLine)
{
	if(pLine[0] == '/')
		return false;
	if(g_Config.m_ClTranslateSend && str_length(pLine) >= 2 && HasLetters(pLine))
	{
		Translate(pLine, g_Config.m_ClTranslateSendLang, true, "", Team);
		return true;
	}
	if(m_SayQueue.empty())
		return false;

	// nothing to translate, but it must not overtake the pending messages
	SJob Job;
	Job.m_Team = Team;
	Job.m_Say = true;
	Job.m_Text = pLine;
	Job.m_Result = pLine;
	Job.m_Ready = true;
	QueueSay(std::move(Job));
	return true;
}
