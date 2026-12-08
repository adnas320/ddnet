#ifndef GAME_CLIENT_COMPONENTS_TRANSLATOR_H
#define GAME_CLIENT_COMPONENTS_TRANSLATOR_H

#include <engine/console.h>
#include <engine/http.h>

#include <game/client/component.h>

#include <deque>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// Translates incoming chat messages. Requests run in the background with a queue, a cache,
// several services as fallback and retries, so it works for the whole session.
class CTranslator : public CComponent
{
	struct SJob
	{
		std::string m_Text;
		std::string m_Name; // empty: no name prefix
		std::string m_Target;
		int m_Team = 0;
		bool m_Say = false; // send the translation to the chat instead of showing it
		int m_Service = 0; // index in the service table
		int m_Started = 0;
		float m_Deadline = 0.0f;
		float m_LastStart = 0.0f;
		std::string m_Errors;
		std::vector<std::pair<int, std::shared_ptr<IHttpRequest>>> m_vReqs;
	};
	std::deque<SJob> m_Queue;
	std::vector<SJob> m_vActive;
	std::map<std::string, std::string> m_Cache;
	float m_LastErrorEcho = -100.0f;
	int m_Preferred = 1; // last working service
	float m_GeminiSkipUntil = 0.0f;
	bool Usable(int Index, float Now) const;

	void Start(SJob &Job);
	bool Parse(int Service, const IHttpRequest &Req, std::string &Result, std::string &Detected) const;
	void Deliver(const SJob &Job, const std::string &Result);
	static void ConTrSay(IConsole::IResult *pResult, void *pUserData);

public:
	int Sizeof() const override { return sizeof(*this); }
	void OnConsoleInit() override;
	void OnRender() override;
	void OnReset() override;

	// Called for each new chat line from another player.
	void RequestChat(int ClientId, const char *pText);
	void Translate(const char *pText, const char *pTarget, bool Say, const char *pName = "", int Team = 0);
	// Translates the own message and sends the translation instead of it. Returns false if it was not handled.
	bool SendTranslated(int Team, const char *pLine);
	int Pending() const { return (int)(m_Queue.size() + m_vActive.size()); }
};

#endif
