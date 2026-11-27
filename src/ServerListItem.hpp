#ifndef DRAWATTACK_SERVERLISTITEM_HPP
#define DRAWATTACK_SERVERLISTITEM_HPP

#include <cpp3ds/Network.hpp>
#include <atomic>
#include <TweenEngine/TweenManager.h>
#include "TweenTransformable.hpp"
#include "GUI/Button.hpp"

namespace DrawAttack {

class ServerListItem : public cpp3ds::Drawable, public util3ds::TweenTransformable {
public:
	ServerListItem(const char* ip, unsigned short port);
	static void releaseGraphicsResources();
	~ServerListItem();
	void ping(cpp3ds::Time timeout);
	void setActive(bool active);
	bool getActive() const;
	cpp3ds::IpAddress getIp() const;
	const std::string& getHost() const;
	cpp3ds::FloatRect getRect() const;
	unsigned short getPort() const;
	unsigned short getPing() const;

	bool isPinging() const;

	void update(float delta);

	void threadFunc();
protected:
	virtual void draw(cpp3ds::RenderTarget &target, cpp3ds::RenderStates states) const;

private:


	static cpp3ds::Texture m_texture;
	cpp3ds::IpAddress m_ip;
	std::string m_host;
	unsigned short m_port;
	unsigned short m_ping;
	gui3ds::Button m_button;
	bool m_active;
	cpp3ds::Thread m_thread;
	cpp3ds::Time m_pingTimeout;
	TweenEngine::TweenManager m_tweenManager;
	std::atomic<bool> m_pinging;
};

} // namespace DrawAttack

#endif // DRAWATTACK_SERVERLISTITEM_HPP
