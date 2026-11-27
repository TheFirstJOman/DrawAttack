#ifndef DRAWATTACK_SERVERLIST_HPP
#define DRAWATTACK_SERVERLIST_HPP

#include <vector>
#include <cpp3ds/Graphics.hpp>
#include <cpp3ds/Network.hpp>
#include <TweenEngine/TweenManager.h>
#include "ServerListItem.hpp"
#include "Network/ServerAddress.hpp"

namespace DrawAttack {

class ServerList: public cpp3ds::Drawable {
public:
	ServerList();
	void reload();
	void deselect();
	void ping(cpp3ds::Time timeout);
	void addServer(const char* ip, unsigned short port);
	bool processEvent(const cpp3ds::Event& event);
	void update(float delta);
	ServerListItem* getSelectedItem();
	bool isLoading() const;
	unsigned int getPage() const;
	unsigned int getPageCount() const;

protected:
	void draw(cpp3ds::RenderTarget& target, cpp3ds::RenderStates states) const;

private:
	std::vector<std::unique_ptr<ServerListItem>> m_servers;
	TweenEngine::TweenManager   m_tweenManager;
	ServerListItem*             m_selected;
	unsigned int                m_page;
};

} // namespace DrawAttack

#endif // DRAWATTACK_SERVERLIST_HPP
