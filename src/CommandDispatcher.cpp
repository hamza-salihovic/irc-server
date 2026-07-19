#include "CommandDispatcher.hpp"
#include "./networking/Client.hpp"
#include "./networking/NetworkHost.hpp"
#include "./event/EventQueue.hpp"
//Channel events
#include "./event/events/channel/ChannelCreateEvent.hpp"
#include "./event/events/channel/ChannelDeleteEvent.hpp"
#include "./event/events/channel/ChannelOpEvent.hpp"
#include "./event/events/channel/ChannelTypeChangeEvent.hpp"
//Client events
#include "./event/events/client/ClientLeaveEvent.hpp"
#include "./event/events/client/ClientRecvEvent.hpp"
#include "./event/events/client/ClientSendEvent.hpp"
#include "./event/events/client/ClientSwitchEvent.hpp"
//idk and idc
#include "Replies.hpp"
#include "./event/HandlerList.hpp"
#include "event/Event.hpp"
#include "util/Logger.hpp"
#include <iostream>
#include <cstdlib>
#include <sstream>
#include <cctype>
#include <set>

static CommandDispatcher *g_dispatcher = NULL;

namespace
{
	bool isChannelName(const std::string& name)
	{
		if (name.empty())
			return (false);
		char c = name[0];
		return (c == '#' || c == '&' || c == '+' || c == '!');
	}

	bool isValidNick(const std::string& nick)
	{
		if (nick.empty() || nick.size() > 30)
			return (false);
		const std::string special = "[]\\`_^{|}";
		if (!std::isalpha(static_cast<unsigned char>(nick[0]))
			&& special.find(nick[0]) == std::string::npos)
			return (false);
		for (std::string::size_type i = 1; i < nick.size(); ++i)
		{
			char c = nick[i];
			if (!std::isalnum(static_cast<unsigned char>(c))
				&& c != '-' && special.find(c) == std::string::npos)
				return (false);
		}
		return (true);
	}
}

CommandDispatcher::CommandDispatcher(const std::string& serverPassword)
: _serverPassword(serverPassword)
{
	g_dispatcher = this;

	_handlers["CAP"]     = &CommandDispatcher::handleCap;
	_handlers["PING"]    = &CommandDispatcher::handlePing;
	_handlers["PASS"]    = &CommandDispatcher::handlePass;
	_handlers["NICK"]    = &CommandDispatcher::handleNick;
	_handlers["USER"]    = &CommandDispatcher::handleUser;
	_handlers["QUIT"]    = &CommandDispatcher::handleQuit;
	_handlers["JOIN"]    = &CommandDispatcher::handleJoin;
	_handlers["PART"]    = &CommandDispatcher::handlePart;
	_handlers["PRIVMSG"] = &CommandDispatcher::handlePrivmsg;
	_handlers["NOTICE"]  = &CommandDispatcher::handleNotice;
	_handlers["MODE"]    = &CommandDispatcher::handleMode;
	_handlers["TOPIC"]   = &CommandDispatcher::handleTopic;
	_handlers["INVITE"]  = &CommandDispatcher::handleInvite;
	_handlers["KICK"]    = &CommandDispatcher::handleKick;
}

CommandDispatcher::~CommandDispatcher()
{
	g_dispatcher = NULL;
}

/*---------- Event Consumers ----------*/

//Channel events
void onChannelCreate(Event *event) {
	ChannelCreateEvent *createEvent = dynamic_cast<ChannelCreateEvent*>(event);
	if (!createEvent) {
		Logger::error << "Consumer received invalid channel create event" << std::endl;
		return;
	}
	if (createEvent->isCancelled()) {
		Logger::warn << "Channel create event cancelled" << std::endl;
		delete createEvent->getChannel();
		return;
	}
	Channel *channel = createEvent->getChannel();
	if (!channel) {
		Logger::error << "Channel create event has NULL channel" << std::endl;
		return;
	}
	g_host.addChannel(channel);
	Logger::info << "Created channel " << *channel << std::endl;
}

void onChannelDelete(Event *event) {
	ChannelDeleteEvent *deleteEvent = dynamic_cast<ChannelDeleteEvent*>(event);
	if (!deleteEvent) {
		Logger::error << "Consumer received invalid channel delete event" << std::endl;
		return;
	}
	if (deleteEvent->isCancelled()) {
		Logger::warn << "Channel delete event cancelled" << std::endl;
		return;
	}
	Channel *channel = deleteEvent->getChannel();
	if (!channel) {
		Logger::error << "Channel delete event has NULL channel" << std::endl;
		return;
	}
	//TODO: Move any remaining users out of the channel
	Logger::info << "Deleting channel " << *channel << std::endl;
	g_host.rmChannel(channel);
}

void onChannelOp(Event *event) {
	ChannelOpEvent *opEvent = dynamic_cast<ChannelOpEvent*>(event);
	if (!opEvent) {
		Logger::error << "Consumer received invalid channel op event" << std::endl;
		return;
	}
	if (opEvent->isCancelled()) {
		Logger::warn << "Channel op event cancelled" << std::endl;
		return;
	}
	Client *client = opEvent->getUser();
	Channel *channel = opEvent->getChannel();
	if (!client || !channel) {
		Logger::error << "Channel op event has NULL client or channel" << std::endl;
		return;
	}
	if (opEvent->isPromotion()) {
		channel->addOperator(client);
		Logger::info << "Promoted " << *client << " to operator on " << *channel << std::endl;
	}
	else {
		channel->rmOperator(client);
		Logger::info << "Demoted " << *client << " from operator on " << *channel << std::endl;
	}
}

void onChannelTypeChange(Event *event) {
	ChannelTypeChangeEvent *typeEvent = dynamic_cast<ChannelTypeChangeEvent*>(event);
	if (!typeEvent) {
		Logger::error << "Consumer received invalid channel type change event" << std::endl;
		return;
	}
	if (typeEvent->isCancelled()) {
		Logger::warn << "Channel type change event cancelled" << std::endl;
		return;
	}
	Channel *channel = typeEvent->getChannel();
	if (!channel) {
		Logger::error << "Channel type change event has NULL channel" << std::endl;
		return;
	}
	Channel::Type type = typeEvent->getType();
	channel->setPrefix(type);
	Logger::debug << "Changed type of channel " << *channel << std::endl;
}

//Client events

static void onClientRecv(Event *event)
{
	ClientRecvEvent *recvEvent = dynamic_cast<ClientRecvEvent*>(event);
	if (!recvEvent || !g_dispatcher) {
		Logger::warn << "Consumer received invalid recv event" << std::endl;
		return;
	}
	if (recvEvent->isCancelled()) {
		Logger::warn << "Consumer received cancelled recv event" << std::endl;
		return;
	}

	Client *client = recvEvent->getClient();
	if (!client) {
		Logger::warn << "Invalid client in recv event" << std::endl;
		return;
	}
	if (client->isMarkedForDeath() || !client->isConnected()) {
		Logger::debug << "Dropping queued command from dead/disconnected client " << *client << std::endl;
		return;
	}

	try
	{
		Message msg(recvEvent->getData(), client->getSocket());
		g_dispatcher->dispatch(*client, msg);
	}
	catch (const std::exception &e)
	{
		Logger::warn << "Invalid message from " << *client << ": " << e.what() << std::endl;
	}
}

void onClientLeave(Event *event) {
	ClientLeaveEvent *leaveEvent = dynamic_cast<ClientLeaveEvent*>(event);
	if (!leaveEvent) {
		Logger::error << "Consumer received invalid client leave event" << std::endl;
		return;
	}
	Client *client = leaveEvent->getClient();
	if (!client) {
		Logger::error << "Client leave event has NULL client" << std::endl;
		return;
	}

	Logger::info << "Client leaving: " << *client << std::endl;

	client->markForDeath();
}


void onClientSwitch(Event *event) {
	ClientSwitchEvent *switchEvent = dynamic_cast<ClientSwitchEvent*>(event);
	if (!switchEvent) {
		Logger::error << "Consumer received invalid client switch event" << std::endl;
		return;
	}
	//TODO: Figure out a use for this event lmao
	Logger::debug << "Client switch event received (unused)" << std::endl;
}

void CommandDispatcher::registerHandler()
{
	ChannelCreateEvent(NULL).getHandlerList().registerHandler(
		onChannelCreate, HandlerList::CONSUMER);
	ChannelDeleteEvent(NULL).getHandlerList().registerHandler(
		onChannelDelete, HandlerList::CONSUMER);
	ChannelOpEvent(NULL, NULL, false).getHandlerList().registerHandler(
		onChannelOp, HandlerList::CONSUMER);
	ChannelTypeChangeEvent(NULL, Channel::TINVAL).getHandlerList().registerHandler(
		onChannelTypeChange, HandlerList::CONSUMER);
	
	ClientLeaveEvent(NULL).getHandlerList().registerHandler(
		onClientLeave, HandlerList::LOWEST);
	ClientRecvEvent(NULL, "").getHandlerList().registerHandler(
		onClientRecv, HandlerList::CONSUMER);
	ClientSwitchEvent(NULL, NULL).getHandlerList().registerHandler(
		onClientSwitch, HandlerList::CONSUMER);
}

void CommandDispatcher::dispatch(Client& client, const Message& msg)
{
	std::string command = msg.getCommand();
	std::map<std::string, CommandHandler>::iterator it = _handlers.find(command);

	if (it != _handlers.end())
	{
		Logger::debug << "Dispatching " << command << " from " << client << std::endl;
		CommandHandler handler = it->second;
		(this->*handler)(client, msg);
	}
	else
	{
		Logger::warn << "Unknown command \"" << command << "\" from " << client << std::endl;
		std::string target = client.nick.empty() ? "*" : client.nick;
		reply(client, ERR_NOSUCHCOMMAND(target, NetworkHost::name, command));
	}
}

void CommandDispatcher::tryCompleteRegistration(Client& client)
{
	if (client.registered)
		return;
	if ((client.passReceived || _serverPassword == "") && client.nickReceived && client.userReceived)
	{
		client.registered = true;
		Logger::info << "Client registered: " << client << std::endl;
		reply(client, RPL_WELCOME(client.nick, client.user, NetworkHost::name));
		reply(client, RPL_YOURHOST(client.nick, NetworkHost::name));
		reply(client, RPL_CREATED(client.nick, NetworkHost::name, "today"));
		reply(client, RPL_MYINFO(client.nick, NetworkHost::name));
	}
}

void CommandDispatcher::handlePing(Client& client, const Message& msg)
{
	std::string token = msg.getParams().empty() ? "server" : msg.getParams()[0];
	std::string pong = ":" + NetworkHost::name + " PONG " + NetworkHost::name + " :" + token;
	reply(client, pong);
}

void CommandDispatcher::handleCap(Client& client, const Message& msg)
{
	const Message::t_params &params = msg.getParams();
	std::string subcommand = params.empty() ? "" : params[0];

	if (subcommand == "LS")
	{
		std::string r = ":" + NetworkHost::name + " CAP * LS :";
		reply(client, r);
	}
	else if (subcommand == "REQ")
	{
		std::string capParam = (params.size() > 1) ? params[1] : "";
		std::string r = ":" + NetworkHost::name + " CAP * NAK :" + capParam;
		reply(client, r);
	}
}

void CommandDispatcher::handlePass(Client& client, const Message& msg)
{
	std::string target = client.nick.empty() ? "*" : client.nick;

	if (client.registered)
	{
		reply(client, ERR_ALREADYREGISTRED(target, NetworkHost::name));
		return;
	}
	if (msg.getParams().empty())
	{
		reply(client, ERR_NEEDMOREPARAMS(target, NetworkHost::name, "PASS"));
		return;
	}
	if (msg.getParams()[0] != _serverPassword)		//TODO: FIX the password logic. If no password is set, everything will pass!
	{
		Logger::warn << "Password mismatch from " << client << std::endl;
		reply(client, ERR_PASSWDMISMATCH(target, NetworkHost::name));
		return;
	}
	client.passReceived = true;
	Logger::debug << "Password accepted for " << client << std::endl;
	tryCompleteRegistration(client);
}

void CommandDispatcher::handleNick(Client& client, const Message& msg)
{
	std::string target = client.nick.empty() ? "*" : client.nick;

	if (msg.getParams().empty())
	{
		reply(client, ERR_NONICKNAMEGIVEN(target, NetworkHost::name));
		return;
	}

	std::string newNick = msg.getParams()[0];

	if (!isValidNick(newNick))
	{
		Logger::debug << "Invalid nick \"" << newNick << "\" from " << client << std::endl;
		reply(client, ERR_ERRONEUSNICKNAME(target, NetworkHost::name, newNick));
		return;
	}
	Client* existing = findClientByNick(newNick);
	if (existing && existing != &client)
	{
		Logger::debug << "Nick \"" << newNick << "\" already in use (from " << client << ")" << std::endl;
		reply(client, ERR_NICKNAMEINUSE(target, NetworkHost::name, newNick));
		return;
	}

	std::string oldMask = client.mask();
	std::string oldNick = client.nick;
	client.nick = newNick;
	client.nickReceived = true;

	if (client.registered)
	{
		Logger::info << "Nick change: " << oldNick << " -> " << newNick
			<< " (" << client << ")" << std::endl;
		std::string nickLine = ":" + oldMask + " NICK " + newNick;
		std::set<int> notified;
		notified.insert(client.getSocket());
		const std::list<Channel*> &channels = g_host.getChannels();
		for (std::list<Channel*>::const_iterator it = channels.begin();
			it != channels.end(); ++it)
		{
			if ((*it)->hasUser(client.getSocket()))
			{
				const std::map<int, Client*> &users = (*it)->getUsers();
				for (std::map<int, Client*>::const_iterator uit = users.begin();
					uit != users.end(); ++uit)
				{
					if (notified.find(uit->first) != notified.end())
						continue;
					notified.insert(uit->first);
					reply(*uit->second, nickLine);
				}
			}
		}

		reply(client, ":" + oldMask + " NICK " + newNick);
	}
	else
	{
		Logger::debug << "Nick set to \"" << newNick << "\" for " << client << std::endl;
	}
	tryCompleteRegistration(client);
}

void CommandDispatcher::handleUser(Client& client, const Message& msg)
{
	std::string target = client.nick.empty() ? "*" : client.nick;

	if (client.registered)
	{
		reply(client, ERR_ALREADYREGISTRED(target, NetworkHost::name));
		return;
	}
	if (msg.getParams().size() < 4)
	{
		reply(client, ERR_NEEDMOREPARAMS(target, NetworkHost::name, "USER"));
		return;
	}
	client.user = msg.getParams()[0];
	client.realname = msg.getParams()[3];
	client.userReceived = true;
	tryCompleteRegistration(client);
}

void CommandDispatcher::handleQuit(Client& client, const Message& msg)
{
	std::string reason = "Client quit";
	if (!msg.getParams().empty())
		reason = msg.getParams()[0];

	Logger::info << "QUIT from " << client << ": " << reason << std::endl;

	std::string errorLine = ":" + NetworkHost::name + " ERROR :Closing connection: " + reason + "\r\n";
	client.sendNow(errorLine);

	client.kill(reason);
}

void CommandDispatcher::handleJoin(Client& client, const Message& msg)
{
	std::string target = client.nick.empty() ? "*" : client.nick;
	if (!client.registered)
	{
		reply(client, ERR_NOTREGISTERED(target, NetworkHost::name));
		return;
	}

	const Message::t_params &params = msg.getParams();
	if (params.empty())
	{
		reply(client, ERR_NEEDMOREPARAMS(target, NetworkHost::name, "JOIN"));
		return;
	}
	std::string channelName = params[0];
	Channel *channel = g_host.getChannel(channelName);

	if (!channel)
	{
		try
		{
			channel = new Channel(channelName);
			g_host.addChannel(channel);
			Logger::info << "Created channel " << *channel << " for " << client << std::endl;
		}
		catch (const std::exception &e)
		{
			if (channel && !g_host.getChannel(channelName))
			{
				delete channel;
			}
			Logger::warn << "Failed to create channel \"" << channelName
				<< "\": " << e.what() << std::endl;
			reply(client, ERR_NOSUCHCHANNEL(target, NetworkHost::name, channelName));
			return;
		}
	}

	bool isFirstUser = channel->getUsers().empty();

	Channel::Mode inviteMode = Channel::INVITEONLY;
	std::string mask = client.mask();
	if (channel->isModeSet(inviteMode) && !channel->isInvited(mask))
	{
		Logger::debug << client << " denied JOIN " << *channel << " (invite-only)" << std::endl;
		reply(client, ERR_INVITEONLYCHAN(target, NetworkHost::name, channelName));
		return;
	}

	Channel::Mode keyMode = Channel::KEY;
	bool keyRequired = channel->isModeSet(keyMode) || !channel->getKey().empty();
	if (keyRequired)
	{
		if (params.size() < 2 || params[1] != channel->getKey())
		{
			Logger::debug << client << " denied JOIN " << *channel << " (bad key)" << std::endl;
			reply(client, ERR_BADCHANNELKEY(target, NetworkHost::name, channelName));
			return;
		}
	}

	Channel::Mode limitMode = Channel::USERLIMIT;
	if (channel->isModeSet(limitMode))
	{
		if (static_cast<int>(channel->getUsers().size()) >= channel->getUserLimit())
		{
			Logger::debug << client << " denied JOIN " << *channel << " (full)" << std::endl;
			reply(client, ERR_CHANNELISFULL(target, NetworkHost::name, channelName));
			return;
		}
	}

	channel->addUser(&client);
	if (isFirstUser)
		channel->addOperator(&client);

	Logger::info << client << " joined " << *channel
		<< (isFirstUser ? " as operator" : "") << std::endl;

	std::string joinLine = ":" + client.mask() + " JOIN " + channel->getName() + "\r\n";
	channel->broadcast(joinLine);

	if (channel->getTopic().empty())
		reply(client, RPL_NOTOPIC(target, NetworkHost::name, channel->getName()));
	else
		reply(client, RPL_TOPIC(target, NetworkHost::name, channel->getName(), channel->getTopic()));

	std::string users;
	for (std::map<int, Client*>::const_iterator uit = channel->getUsers().begin();
		uit != channel->getUsers().end(); ++uit)
	{
		if (!users.empty())
			users += " ";
		if (channel->isOperator(uit->second))
			users += "@";
		users += uit->second->nick;
	}
	reply(client, RPL_NAMREPLY(target, NetworkHost::name, "=", channel->getName(), users));
	reply(client, RPL_ENDOFNAMES(target, NetworkHost::name, channel->getName()));
}

void CommandDispatcher::handlePart(Client& client, const Message& msg)
{
	std::string target = client.nick.empty() ? "*" : client.nick;
	if (!client.registered)
	{
		reply(client, ERR_NOTREGISTERED(target, NetworkHost::name));
		return;
	}

	const Message::t_params &params = msg.getParams();
	if (params.empty())
	{
		reply(client, ERR_NEEDMOREPARAMS(target, NetworkHost::name, "PART"));
		return;
	}

	std::string channelName = params[0];
	Channel *channel = g_host.getChannel(channelName);
	if (!channel)
	{
		reply(client, ERR_NOSUCHCHANNEL(target, NetworkHost::name, channelName));
		return;
	}
	if (!channel->hasUser(client.getSocket()))
	{
		reply(client, ERR_NOTONCHANNEL(target, NetworkHost::name, channelName));
		return;
	}

	std::string reason = (params.size() > 1) ? params[1] : "Leaving";
	std::string partLine = ":" + client.mask() + " PART " + channelName + " :" + reason + "\r\n";
	Logger::info << client << " parted " << *channel << ": " << reason << std::endl;
	client.queueSend(partLine);
	channel->rmUser(&client, partLine);
}

void CommandDispatcher::handlePrivmsg(Client& client, const Message& msg)
{
	std::string target = client.nick.empty() ? "*" : client.nick;
	if (!client.registered)
	{
		reply(client, ERR_NOTREGISTERED(target, NetworkHost::name));
		return;
	}

	const Message::t_params &params = msg.getParams();
	if (params.empty())
	{
		reply(client, ERR_NORECIPIENT(target, NetworkHost::name, "PRIVMSG"));
		return;
	}
	if (params.size() < 2)
	{
		reply(client, ERR_NOTEXTTOSEND(target, NetworkHost::name));
		return;
	}

	std::string targetName = params[0];
	std::string text = params[1];
	std::string line = ":" + client.mask() + " PRIVMSG " + targetName + " :" + text;

	Logger::debug << client << " PRIVMSG " << targetName << std::endl;

	if (isChannelName(targetName))
	{
		Channel *channel = g_host.getChannel(targetName);
		if (!channel)
		{
			reply(client, ERR_NOSUCHCHANNEL(target, NetworkHost::name, targetName));
			return;
		}
		if (!channel->hasUser(client.getSocket()))
		{
			reply(client, ERR_NOTONCHANNEL(target, NetworkHost::name, targetName));
			return;
		}
		for (std::map<int, Client*>::const_iterator uit = channel->getUsers().begin();
			uit != channel->getUsers().end(); ++uit)
		{
			if (uit->second->getSocket() == client.getSocket())
				continue;
			reply(*uit->second, line);
		}
	}
	else
	{
		Client *targetClient = findClientByNick(targetName);
		if (!targetClient)
		{
			reply(client, ERR_NOSUCHNICK(target, NetworkHost::name, targetName));
			return;
		}
		reply(*targetClient, line);
	}
}
void CommandDispatcher::handleNotice(Client& client, const Message& msg)
{
	if (!client.registered)
	{
		return;
	}

	const Message::t_params &params = msg.getParams();
	if (params.empty() || params.size() < 2)
	{
		return;
	}

	std::string targetName = params[0];
	std::string text = params[1];
	std::string line = ":" + client.mask() + " NOTICE " + targetName + " :" + text;

	Logger::debug << client << " NOTICE " << targetName << std::endl;

	if (isChannelName(targetName))
	{
		Channel *channel = g_host.getChannel(targetName);
		if (!channel)
			return;  // silent
		if (!channel->hasUser(client.getSocket()))
			return;  // silent
		for (std::map<int, Client*>::const_iterator uit = channel->getUsers().begin();
			uit != channel->getUsers().end(); ++uit)
		{
			if (uit->second->getSocket() == client.getSocket())
				continue;
			reply(*uit->second, line);
		}
	}
	else
	{
		Client *targetClient = findClientByNick(targetName);
		if (!targetClient)
			return;  // silent — no ERR_NOSUCHNICK
		reply(*targetClient, line);
	}
}

void CommandDispatcher::handleMode(Client& client, const Message& msg)
{
	std::string target = client.nick.empty() ? "*" : client.nick;
	if (!client.registered)
	{
		reply(client, ERR_NOTREGISTERED(target, NetworkHost::name));
		return;
	}

	const Message::t_params &params = msg.getParams();
	if (params.empty())
	{
		reply(client, ERR_NEEDMOREPARAMS(target, NetworkHost::name, "MODE"));
		return;
	}

	std::string modeTarget = params[0];

	if (params.size() == 1)
	{
		if (isChannelName(modeTarget))
		{
			Channel *channel = g_host.getChannel(modeTarget);
			if (!channel)
			{
				reply(client, ERR_NOSUCHCHANNEL(target, NetworkHost::name, modeTarget));
				return;
			}
			std::string activeModes = "+";
			std::string modeArgs;
			Channel::Mode m;

			m = Channel::INVITEONLY;
			if (channel->isModeSet(m))
				activeModes += 'i';

			m = Channel::PROTECTEDTOPIC;
			if (channel->isModeSet(m))
				activeModes += 't';

			m = Channel::KEY;
			if (channel->isModeSet(m))
			{
				activeModes += 'k';
				if (!modeArgs.empty()) modeArgs += " ";
				modeArgs += channel->getKey();
			}

			m = Channel::USERLIMIT;
			if (channel->isModeSet(m))
			{
				activeModes += 'l';
				if (!modeArgs.empty()) modeArgs += " ";
				std::ostringstream oss;
				oss << channel->getUserLimit();
				modeArgs += oss.str();
			}

			reply(client, RPL_CHANNELMODEIS(target, NetworkHost::name, modeTarget, activeModes, modeArgs));
			return;
		}
		else
		{
			if (modeTarget != client.nick)
			{
				reply(client, ERR_USERSDONTMATCH(target, NetworkHost::name));
				return;
			}
			reply(client, RPL_UMODEIS(target, NetworkHost::name, "+i"));
			return;
		}
	}
	if (!isChannelName(modeTarget))
	{
		if (modeTarget != client.nick)
		{
			reply(client, ERR_USERSDONTMATCH(target, NetworkHost::name));
			return;
		}
		std::string modeStr = params[1];
		reply(client, ":" + client.mask() + " MODE " + client.nick + " " + modeStr);
		return;
	}
	Channel *channel = g_host.getChannel(modeTarget);
	if (!channel)
	{
		reply(client, ERR_NOSUCHCHANNEL(target, NetworkHost::name, modeTarget));
		return;
	}
	// to silence MODE #channel b
	if (params.size() == 2 && params[1] == "b")
	{
		reply(client, RPL_ENDOFBANLIST(target, NetworkHost::name, modeTarget));
		return;
	}
	if (!channel->isOperator(&client))
	{
		reply(client, ERR_CHANOPRIVSNEEDED(target, NetworkHost::name, modeTarget));
		return;
	}

	std::string modes = params[1];
	if (modes.empty())
		return;

	bool add = true;
	if (modes[0] == '+')
		add = true;
	else if (modes[0] == '-')
		add = false;
	else
		return;

	size_t argIndex = 2;
	std::string outModes;
	std::string outArgs;
	char lastSign = '\0';

	for (size_t i = 1; i < modes.size(); ++i)
	{
		char c = modes[i];

		// direction toggle
		if (c == '+' || c == '-')
		{
			add = (c == '+');
			continue;
		}

		// argument consumer
		// Returns the next argument from the param list, or sends an error and returns empty on underflow (caller must skip).
		std::string arg;
		bool argOk = true;
		if (c == 'k' || c == 'l' || c == 'o')
		{
			if (add || c == 'o')
			{
				if (argIndex < params.size())
					arg = params[argIndex++];
				else
				{
					reply(client, ERR_NEEDMOREPARAMS(target, NetworkHost::name, "MODE"));
					argOk = false;
				}
			}
		}
		if (!argOk)
			continue;

		// flag application
		switch (c)
		{
			case 'i':
			{
				Channel::Mode m = Channel::INVITEONLY;
				channel->setMode(m, add);
				break;
			}
			case 't':
			{
				Channel::Mode m = Channel::PROTECTEDTOPIC;
				channel->setMode(m, add);
				break;
			}
			case 'k':
			{
				Channel::Mode m = Channel::KEY;
				if (add)
				{
					channel->setKey(arg);
					channel->setMode(m, true);
				}
				else
				{
					channel->clearKey();
					channel->setMode(m, false);
				}
				break;
			}
			case 'l':
			{
				Channel::Mode m = Channel::USERLIMIT;
				if (add)
				{
					int limit = std::atoi(arg.c_str());
					if (limit < 0)
						limit = 0;
					channel->setUserLimit(limit);
					channel->setMode(m, true);
				}
				else
				{
					channel->clearUserLimit();
					channel->setMode(m, false);
				}
				break;
			}
			case 'o':
			{
				Client *targetClient = findClientByNick(arg);
				if (!targetClient)
				{
					reply(client, ERR_NOSUCHNICK(target, NetworkHost::name, arg));
					continue;
				}
				if (!channel->hasUser(targetClient->getSocket()))
				{
					reply(client, ERR_USERNOTINCHANNEL(target, NetworkHost::name, arg, modeTarget));
					continue;
				}
				if (add)
					channel->addOperator(targetClient);
				else
					channel->rmOperator(targetClient);
				break;
			}
			default:
			{
				// Unknown mode character: report 472, skip it.
				std::string charStr(1, c);
				reply(client, ERR_UNKNOWNMODE(target, NetworkHost::name, charStr));
				continue;
			}
		}

		// record successful change
		// continue in the default case prevents reaching here for unknown flags, so only valid modes appear in the output.
		char currentSign = add ? '+' : '-';
		if (currentSign != lastSign)
		{
			outModes += currentSign;
			lastSign = currentSign;
		}
		outModes += c;

		if (!arg.empty())
		{
			if (!outArgs.empty())
				outArgs += " ";
			outArgs += arg;
		}
	}

	if (outModes.empty())
		return;

	std::string modeLine = ":" + client.mask() + " MODE " + modeTarget + " " + outModes;
	if (!outArgs.empty())
		modeLine += " " + outArgs;
	modeLine += "\r\n";
	Logger::info << client << " MODE " << modeTarget << " " << outModes
		<< (outArgs.empty() ? "" : " ") << outArgs << std::endl;
	channel->broadcast(modeLine);
}

void CommandDispatcher::handleTopic(Client& client, const Message& msg)
{
	std::string target = client.nick.empty() ? "*" : client.nick;
	if (!client.registered)
	{
		reply(client, ERR_NOTREGISTERED(target, NetworkHost::name));
		return;
	}

	const Message::t_params &params = msg.getParams();
	if (params.empty())
	{
		reply(client, ERR_NEEDMOREPARAMS(target, NetworkHost::name, "TOPIC"));
		return;
	}

	std::string channelName = params[0];
	Channel *channel = g_host.getChannel(channelName);
	if (!channel)
	{
		reply(client, ERR_NOSUCHCHANNEL(target, NetworkHost::name, channelName));
		return;
	}
	if (!channel->hasUser(client.getSocket()))
	{
		reply(client, ERR_NOTONCHANNEL(target, NetworkHost::name, channelName));
		return;
	}

	if (params.size() == 1)
	{
		if (channel->getTopic().empty())
			reply(client, RPL_NOTOPIC(target, NetworkHost::name, channelName));
		else
			reply(client, RPL_TOPIC(target, NetworkHost::name, channelName, channel->getTopic()));
		return;
	}

	Channel::Mode protectedTopic = Channel::PROTECTEDTOPIC;
	if (channel->isModeSet(protectedTopic) && !channel->isOperator(&client))
	{
		reply(client, ERR_CHANOPRIVSNEEDED(target, NetworkHost::name, channelName));
		return;
	}

	std::string newTopic = params[1];
	channel->setTopic(newTopic);
	Logger::info << client << " set topic on " << *channel << ": " << newTopic << std::endl;
	std::string line = ":" + client.mask() + " TOPIC " + channelName + " :" + newTopic + "\r\n";
	channel->broadcast(line);
}

void CommandDispatcher::handleInvite(Client& client, const Message& msg)
{
	std::string target = client.nick.empty() ? "*" : client.nick;
	if (!client.registered)
	{
		reply(client, ERR_NOTREGISTERED(target, NetworkHost::name));
		return;
	}

	const Message::t_params &params = msg.getParams();
	if (params.size() < 2)
	{
		reply(client, ERR_NEEDMOREPARAMS(target, NetworkHost::name, "INVITE"));
		return;
	}

	std::string nick = params[0];
	std::string channelName = params[1];

	Channel *channel = g_host.getChannel(channelName);
	if (!channel)
	{
		reply(client, ERR_NOSUCHCHANNEL(target, NetworkHost::name, channelName));
		return;
	}
	if (!channel->hasUser(client.getSocket()))
	{
		reply(client, ERR_NOTONCHANNEL(target, NetworkHost::name, channelName));
		return;
	}

	Channel::Mode inviteOnly = Channel::INVITEONLY;
	if (channel->isModeSet(inviteOnly) && !channel->isOperator(&client))
	{
		reply(client, ERR_CHANOPRIVSNEEDED(target, NetworkHost::name, channelName));
		return;
	}

	Client *targetClient = findClientByNick(nick);
	if (!targetClient)
	{
		reply(client, ERR_NOSUCHNICK(target, NetworkHost::name, nick));
		return;
	}
	if (channel->hasUser(targetClient->getSocket()))
	{
		reply(client, ERR_USERONCHANNEL(target, NetworkHost::name, nick, channelName));
		return;
	}

	std::string mask = targetClient->mask();
	channel->invite(mask);
	Logger::info << client << " invited " << *targetClient
		<< " to " << *channel << std::endl;
	reply(*targetClient, ":" + client.mask() + " INVITE " + nick + " " + channelName);
	reply(client, RPL_INVITING(target, NetworkHost::name, nick, channelName));
}

void CommandDispatcher::handleKick(Client& client, const Message& msg)
{
	std::string target = client.nick.empty() ? "*" : client.nick;
	if (!client.registered)
	{
		reply(client, ERR_NOTREGISTERED(target, NetworkHost::name));
		return;
	}

	const Message::t_params &params = msg.getParams();
	if (params.size() < 2)
	{
		reply(client, ERR_NEEDMOREPARAMS(target, NetworkHost::name, "KICK"));
		return;
	}

	std::string channelName = params[0];
	std::string nick = params[1];
	std::string reason = (params.size() > 2) ? params[2] : "Kicked";

	Channel *channel = g_host.getChannel(channelName);
	if (!channel)
	{
		reply(client, ERR_NOSUCHCHANNEL(target, NetworkHost::name, channelName));
		return;
	}
	if (!channel->isOperator(&client))
	{
		reply(client, ERR_CHANOPRIVSNEEDED(target, NetworkHost::name, channelName));
		return;
	}

	Client *targetClient = findClientByNick(nick);
	if (!targetClient)
	{
		reply(client, ERR_NOSUCHNICK(target, NetworkHost::name, nick));
		return;
	}
	if (!channel->hasUser(targetClient->getSocket()))
	{
		reply(client, ERR_USERNOTINCHANNEL(target, NetworkHost::name, nick, channelName));
		return;
	}

	std::string line = ":" + client.mask() + " KICK " + channelName + " " + nick + " :" + reason + "\r\n";
	Logger::info << client << " kicked " << *targetClient
		<< " from " << *channel << ": " << reason << std::endl;
	targetClient->queueSend(line); // the kicked user must receive the KICK line, shout it stay?
	channel->rmUser(targetClient, line);
}

Client* CommandDispatcher::findClientByNick(const std::string& nick)
{
	return (g_host.getClient(nick, NULL));
}

void CommandDispatcher::reply(Client& client, const std::string& message)
{
	std::string line = message + "\r\n";
	EventQueue::push(new ClientSendEvent(&client, line));
}
