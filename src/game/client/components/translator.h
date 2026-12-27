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

// Translates incoming chat messages and, if enabled, own messages before sending them.
// Requests run in the background with a queue, a cache and several services as fallback.
// Own messages go through a separate queue so they are sent one by one in the typed order.
class CTranslator : public CComponent
{
	struct SJob
	{
		std::string m_Text;
		std::string m_Name; // empty: no name prefix
		std::string m_Result; // empty when ready: translation failed
		std::string m_Target;
		std::string m_Query; // what the services get: the text with slang written out
		std::string m_Source = "auto";
		int m_Team = 0;
		bool m_Say = false; // send the translation to the chat instead of showing it
		bool m_Ready = false; // m_Result is final, no requests needed
		int m_Service = 0; // index in the service table
		int m_Started = 0;
		float m_Deadline = 0.0f;
		float m_LastStart = 0.0f;
		std::string m_Errors;
		std::vector<std::pair<int, std::shared_ptr<IHttpRequest>>> m_vReqs;
	};
	std::deque<SJob> m_Queue;
	std::vector<SJob> m_vActive;
	std::deque<SJob> m_SayQueue;
	float m_LastSay = -100.0f;
	std::map<std::string, std::string> m_Cache;
	float m_LastErrorEcho = -100.0f;
	int m_Preferred = 1; // last working service
	float m_GeminiSkipUntil = 0.0f;
	bool Usable(int Index, float Now) const;

	void Start(SJob &Job);
	bool Parse(int Service, const IHttpRequest &Req, std::string &Result, std::string &Detected) const;
	void Deliver(const SJob &Job);
	// Handles finished and new requests of a job. Returns true when m_Result is final.
	bool Advance(SJob &Job, float Now);
	void QueueSay(SJob &&Job);
	void UpdateSayQueue(float Now);
	static void ConTrSay(IConsole::IResult *pResult, void *pUserData);

public:
	int Sizeof() const override { return sizeof(*this); }
	void OnConsoleInit() override;
	void OnRender() override;
	void OnReset() override;

	// Called for each new chat line from another player.
	void RequestChat(int ClientId, const char *pText);
	void Translate(const char *pText, const char *pTarget, bool Say, const char *pName = "", int Team = 0);
	// Takes over an own message: translated, or unchanged but kept behind pending ones. Returns false if it was not handled.
	bool SendTranslated(int Team, const char *pLine);
	int Pending() const { return (int)(m_Queue.size() + m_vActive.size() + m_SayQueue.size()); }
};

#endif
