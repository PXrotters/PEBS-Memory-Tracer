CXX      := g++
CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -Wpedantic
LDFLAGS  :=

SRCDIR   := src
SRCS     := $(wildcard $(SRCDIR)/*.cpp)
OBJS     := $(SRCS:.cpp=.o)
TARGET   := my_tracer

.PHONY: all clean benchmarks

all: $(TARGET) benchmarks

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(SRCDIR)/%.o: $(SRCDIR)/%.cpp
	$(CXX) $(CXXFLAGS) -c -o $@ $<

benchmarks:
	$(MAKE) -C benchmarks

clean:
	rm -f $(SRCDIR)/*.o $(TARGET)
	$(MAKE) -C benchmarks clean
