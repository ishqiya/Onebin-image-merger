TARGET = onebin
OBJS = main.o 

CXX = g++

CFLAGS = -Wall -Og -g $(MACH_FLAG)

ALL_CPP = $(patsubst %.o,%.cpp,$(OBJS))
ALL_DEP = $(patsubst %.o,%.d,$(OBJS))

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(CFLAGS) -o $(TARGET) $^ $(LDFLAGS)

$(OBJS): %.o : %.cpp
	$(CXX) $(CFLAGS) -c $< -o $@

ifneq ($(MAKECMDGOALS),clean)
include $(ALL_DEP)
endif

$(ALL_DEP): %.d : %.cpp
	$(CXX) $(CFLAGS)  $< > $@

.PHONY: clean clean_dep

clean:
	-rm -rf $(TARGET) $(OBJS)
	-rm -f $(ALL_DEP)

clean_dep:
	-rm -f $(ALL_DEP)

