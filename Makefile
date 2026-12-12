NAME = ircserv

CXX = c++
CXXFLAGS = -Wall -Wextra -Werror -std=c++98 -g -MMD -MP
INCDIR = include

SRCS =	main.cpp \
		src/SystemClock.cpp \
		src/IrcServer.cpp \
		src/Server.cpp \
		src/Connection.cpp \
		src/IrcCaseMapping.cpp \
		src/Message.cpp \
		src/MessageParser.cpp \
		src/Client.cpp \
		src/ClientRegistry.cpp \
		src/Channel.cpp \
		src/ChannelRegistry.cpp \
		src/ReplyBuilder.cpp \
		src/CommandContext.cpp \
		src/CommandDispatcher.cpp \
		src/ConnectionCommands.cpp \
		src/ChannelCommands.cpp \
		src/MessagingCommands.cpp \
		src/OperatorCommands.cpp \
		src/ModeHandlers.cpp \
		src/ModeCommand.cpp \
		src/IrcProtocol.cpp

OBJS = $(SRCS:%.cpp=%.o)
DEPS = $(OBJS:.o=.d)

all : $(NAME)

%.o : %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@ -I $(INCDIR)

$(NAME) : $(OBJS)
	$(CXX) $(OBJS) -o $@

clean:
	rm -f $(OBJS) $(DEPS)

fclean: clean
	rm -f $(NAME)

re: fclean all

-include $(DEPS)

.PHONY: all clean fclean re
