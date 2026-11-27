#include <TweenEngine/Tween.h>
#include <sstream>
#include <algorithm>
#include "ServerList.hpp"
#include "Notification.hpp"
#include "Network/PBJHttp.hpp"

using namespace cpp3ds;
using namespace TweenEngine;

namespace DrawAttack {


ServerList::ServerList()
: m_selected(nullptr)
, m_page(0)
{
}


void ServerList::reload()
{
    deselect();
    m_page = 0;
    m_servers.clear();

    // Directory access only happens after the player explicitly chooses
    // "Online servers". HTTPS is handled by the native 3DS HTTPC service.
    const PBJHttpResult response = pbjHttpGet("/servers.txt");
    if (response.isHttpSuccess())
    {
        std::istringstream stream(response.body);
        std::string line;
        while (std::getline(stream, line)) {
            ServerAddress address;
            if (parseServerAddress(line, address)) {
                addServer(address.host.c_str(), address.port);
            } else if (!line.empty() && line[0] != '#') {
                err() << "Improper server address format: " << line << std::endl;
            }
        }

        for (auto& item : m_servers) {
            item->move(-320.f, 0);
            item->ping(cpp3ds::seconds(2));
        }
        if (m_servers.empty())
            Notification::spawn(_("No approved servers are listed yet."));
    }
    else
    {
        if (response.resultCode != 0) {
            Notification::spawn(_("HTTPS %s: %08X",
                response.error.c_str(), response.resultCode));
        } else if (response.transportOk) {
            Notification::spawn(_("PBJ HTTP error: %d", response.statusCode));
        } else {
            Notification::spawn(_("PBJ HTTPS failed: %s",
                response.error.empty() ? "unknown" : response.error.c_str()));
        }
        if (!response.error.empty())
            err() << "PBJ directory: " << response.error << std::endl;
        else
            err() << "PBJ directory returned HTTP " << response.statusCode << std::endl;
    }
}

void ServerList::ping(cpp3ds::Time timeout)
{

}


void ServerList::addServer(const char* ip, unsigned short port)
{
	std::unique_ptr<ServerListItem> item(new ServerListItem(ip, port));
	const float rowY = 4.f + static_cast<float>(m_servers.size() % 4) * 38.f;
	item->setPosition(8.f, rowY);
	m_servers.emplace_back(std::move(item));
}


void ServerList::draw(cpp3ds::RenderTarget &target, cpp3ds::RenderStates states) const
{
	const std::size_t first = static_cast<std::size_t>(m_page) * 4;
	const std::size_t last = std::min(m_servers.size(), first + 4);
	for (std::size_t i = first; i < last; ++i)
		target.draw(*m_servers[i], states);
}


bool ServerList::processEvent(const cpp3ds::Event &event)
{
	if (event.type == Event::KeyPressed) {
		if (event.key.code == cpp3ds::Keyboard::L && m_page > 0) {
			--m_page;
			deselect();
			return false;
		}
		if (event.key.code == cpp3ds::Keyboard::R && m_page + 1 < getPageCount()) {
			++m_page;
			deselect();
			return false;
		}
	}

	if (event.type == Event::TouchEnded) {
		const std::size_t first = static_cast<std::size_t>(m_page) * 4;
		const std::size_t last = std::min(m_servers.size(), first + 4);
		for (std::size_t i = first; i < last; ++i) {
			ServerListItem* item = m_servers[i].get();
			FloatRect rect = item->getRect();
			rect.left += item->getPosition().x;
			rect.top += item->getPosition().y;
			if (rect.contains(event.touch.x, event.touch.y)) {
				if (m_selected)
					m_selected->setActive(false);
				m_selected = item;
				item->setActive(true);
				return false;
			}
		}
	}

	return true;
}


void ServerList::update(float delta) {
	m_tweenManager.update(delta);
	for(auto& item: m_servers) {
		item->update(delta);
	}
}


ServerListItem* ServerList::getSelectedItem() {
	return m_selected;
}


void ServerList::deselect() {
	m_selected = nullptr;
	for(auto& item: m_servers) {
		item->setActive(false);
	}
}


bool ServerList::isLoading() const
{
	for(auto& item: m_servers) {
		if (item->isPinging())
			return true;
	}
	return false;
}

unsigned int ServerList::getPage() const
{
	return m_page;
}

unsigned int ServerList::getPageCount() const
{
	return static_cast<unsigned int>(std::max<std::size_t>(1, (m_servers.size() + 3) / 4));
}

} // namespace DrawAttack
