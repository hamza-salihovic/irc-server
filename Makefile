CHANNELEVENTSDIR = channel
CHANNELEVENTS = ChannelCreateEvent.cpp ChannelDeleteEvent.cpp ChannelOpEvent.cpp \
		ChannelTypeChangeEvent.cpp

CLIENTEVENTSDIR = client
CLIENTEVENTS = ClientJoinEvent.cpp ClientLeaveEvent.cpp ClientRecvEvent.cpp \
		ClientSendEvent.cpp ClientSwitchEvent.cpp

EVENTSDIR = events
EVENTS = ChannelEvent.cpp ClientEvent.cpp \
		$(patsubst %, $(CHANNELEVENTSDIR)/%, $(CHANNELEVENTS)) \
		$(patsubst %, $(CLIENTEVENTSDIR)/%, $(CLIENTEVENTS))

EVENTDIR = event
EVENT = CancellableEvent.cpp Event.cpp EventQueue.cpp HandlerList.cpp \
		$(patsubst %, $(EVENTSDIR)/%, $(EVENTS))

MSGDIR = messages
MSG = Message.cpp

NETDIR = networking
NET = Channel.cpp Client.cpp NetworkHost.cpp

UTILDIR = util
UTIL = LogChannel.cpp Logger.cpp

SRCDIR = src
SRC = main.cpp CommandDispatcher.cpp \
		$(patsubst %, $(EVENTDIR)/%, $(EVENT)) \
		$(patsubst %, $(MSGDIR)/%, $(MSG)) \
		$(patsubst %, $(NETDIR)/%, $(NET)) \
		$(patsubst %, $(UTILDIR)/%, $(UTIL))

OBJDIR = obj
OBJ = $(patsubst %.cpp, $(OBJDIR)/%.o, $(SRC))

NAME = ircserv

CFLAGS = -Wall -Wextra -Werror -std=c++98 -MD -MP -g #-fsanitize=address #-fno-omit-frame-pointer
RM = rm -f

.PHONY = all clean fclean re docs
.DEFAULT_GOAL = all

all: $(NAME)

$(OBJ): $(OBJDIR)/%.o : $(SRCDIR)/%.cpp
	@mkdir -p $(dir $@)
	c++ $(CFLAGS) -c $< -o $@

$(NAME): $(OBJ)
	@echo "Linking executable..."
	c++ $(CFLAGS) $(OBJ) -o $@
	@echo "Done!"

clean:
	$(RM)r $(OBJDIR)

fclean: clean
	$(RM) $(NAME)

re: fclean all

docs: FORCE
ifeq (,$(wildcard Doxyfile))
	@echo "Generating template Doxyfile..."
	@doxygen -g
	@echo "A template Doxyfile has been generated."
	@echo "Please fill it out to generate documentation."
else
	doxygen Doxyfile
endif

FORCE: ;

analyze:
	c++ --analyze $(patsubst %, $(SRCDIR)/%, $(SRC))
	$(RM) *.plist
