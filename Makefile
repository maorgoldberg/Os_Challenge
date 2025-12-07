CXX = g++
CXXFLAGS_BASE = -std=c++11 -g -Wall -Werror -pedantic-errors -DNDEBUG -pthread
CXXFLAGS = $(CXXFLAGS_BASE)

SOURCES = main.cpp Bank.cpp Account.cpp ATM.cpp Command.cpp Logger.cpp RWLock.cpp VIPQueue.cpp Investment.cpp
OBJECTS = $(SOURCES:.cpp=.o)
TARGET = bank

all: $(TARGET)

# Fast test build with reduced timing
fast: CXXFLAGS = $(CXXFLAGS_BASE) -DFAST_TEST
fast: clean $(TARGET)

$(TARGET): $(OBJECTS)
	$(CXX) $(CXXFLAGS) -o $@ $^

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Dependencies
main.o: main.cpp Bank.hpp Logger.hpp ATM.hpp VIPQueue.hpp Command.hpp Account.hpp RWLock.hpp Timing.hpp
Bank.o: Bank.cpp Bank.hpp RWLock.hpp Account.hpp
Account.o: Account.cpp Account.hpp RWLock.hpp
ATM.o: ATM.cpp ATM.hpp Bank.hpp Logger.hpp VIPQueue.hpp Investment.hpp Command.hpp Account.hpp Timing.hpp
Command.o: Command.cpp Command.hpp
Logger.o: Logger.cpp Logger.hpp
RWLock.o: RWLock.cpp RWLock.hpp
VIPQueue.o: VIPQueue.cpp VIPQueue.hpp Command.hpp
Investment.o: Investment.cpp Investment.hpp Bank.hpp Logger.hpp Account.hpp Timing.hpp

clean:
	rm -f $(OBJECTS) $(TARGET)

.PHONY: all clean fast
