MSGDIR = messages
MSG = Message.cpp

NETDIR = networking
NET = Channel.cpp Client.cpp NetworkHost.cpp g_host.cpp

UTILDIR = util
UTIL = LogChannel.cpp Logger.cpp

SRCDIR = src
SRC = main.cpp core/CommandDispatcher.cpp \
		$(patsubst %, $(MSGDIR)/%, $(MSG)) \
		$(patsubst %, $(NETDIR)/%, $(NET)) \
		$(patsubst %, $(UTILDIR)/%, $(UTIL))

OBJDIR = obj
OBJ = $(patsubst %.cpp, $(OBJDIR)/%.o, $(SRC))

NAME = ircserv

CFLAGS = -Wall -Wextra -Werror -std=c++98 -MD -MP -Isrc
DEBUGFLAGS = -g -fsanitize=address #-fno-omit-frame-pointer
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
