CXX ?= c++
WX_CONFIG ?= wx-config

CXXFLAGS := -std=c++23 -Isrc -Wall -Wextra -Wpedantic -Wconversion -Wno-sign-conversion -O2
DEPFLAGS := -MMD -MP
SANFLAGS := -fsanitize=address,undefined -fno-omit-frame-pointer -g -O1
LDFLAGS  := -pthread

# Map third-party wxWidgets -I paths to -isystem so our own C++23 code stays
# strictly warning-free under -Wall -Wextra -Wpedantic -Wconversion.
WX_CXXFLAGS := $(patsubst -I%,-isystem %,$(shell $(WX_CONFIG) --cxxflags))
WX_LIBS     := $(shell $(WX_CONFIG) --libs core,base)

BUILD_DIR := build
OBJ_DIR := $(BUILD_DIR)/obj
SAN_DIR := $(BUILD_DIR)/san

# Pure C++23 core + GUI view-model (zero wxWidgets dependencies; fast & clean under ASan/UBSan).
CORE_SRCS := \
	src/core/detector.cpp \
	src/core/hardware.cpp \
	src/core/engine.cpp \
	src/gui/view_model.cpp

# wxWidgets GUI translation units.
GUI_SRCS := \
	src/gui/firstwork_dialog.cpp \
	src/gui/app.cpp

MAIN_SRC := src/main.cpp

TEST_SRCS := \
	tests/test_main.cpp \
	tests/test_detector.cpp \
	tests/test_engine.cpp \
	tests/test_view_model.cpp

CORE_OBJS := $(patsubst %.cpp,$(OBJ_DIR)/%.o,$(CORE_SRCS))
GUI_OBJS  := $(patsubst %.cpp,$(OBJ_DIR)/%.o,$(GUI_SRCS))
MAIN_OBJ  := $(patsubst %.cpp,$(OBJ_DIR)/%.o,$(MAIN_SRC))
TEST_OBJS := $(patsubst %.cpp,$(OBJ_DIR)/%.o,$(TEST_SRCS))

SAN_CORE_OBJS := $(patsubst %.cpp,$(SAN_DIR)/%.o,$(CORE_SRCS))
SAN_TEST_OBJS := $(patsubst %.cpp,$(SAN_DIR)/%.o,$(TEST_SRCS))

ALL_DEPS := $(CORE_OBJS:.o=.d) $(GUI_OBJS:.o=.d) $(MAIN_OBJ:.o=.d) $(TEST_OBJS:.o=.d) \
            $(SAN_CORE_OBJS:.o=.d) $(SAN_TEST_OBJS:.o=.d)

TARGET := wxfirstwork
TEST_TARGET := wxfirstwork_test
SAN_TARGET := $(BUILD_DIR)/wxfirstwork_test_san
PREFIX ?= /usr/local
MANDIR ?= $(PREFIX)/share/man/man1

.PHONY: all test sanitize hpkg hpkg-stage clean install doc

all: $(TARGET)

$(TARGET): $(CORE_OBJS) $(GUI_OBJS) $(MAIN_OBJ)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(WX_LIBS) $(LDFLAGS)

$(TEST_TARGET): $(CORE_OBJS) $(TEST_OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(SAN_TARGET): $(SAN_CORE_OBJS) $(SAN_TEST_OBJS)
	$(CXX) $(CXXFLAGS) $(SANFLAGS) -o $@ $^ $(LDFLAGS)

$(OBJ_DIR)/src/gui/firstwork_dialog.o: src/gui/firstwork_dialog.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(WX_CXXFLAGS) $(DEPFLAGS) -c $< -o $@

$(OBJ_DIR)/src/gui/app.o: src/gui/app.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(WX_CXXFLAGS) $(DEPFLAGS) -c $< -o $@

$(OBJ_DIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(DEPFLAGS) -c $< -o $@

$(SAN_DIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(SANFLAGS) $(DEPFLAGS) -c $< -o $@

test: $(TEST_TARGET)
	./$(TEST_TARGET)

sanitize: $(SAN_TARGET)
	./$(SAN_TARGET)

hpkg: $(TARGET) wxfirstwork.1 LICENSE
	./scripts/make-hpkg.sh

hpkg-stage: $(TARGET) wxfirstwork.1 LICENSE
	./scripts/make-hpkg.sh --stage-only

install: $(TARGET)
	install -d $(PREFIX)/bin
	install -m 755 $(TARGET) $(PREFIX)/bin/$(TARGET)

doc: wxfirstwork.1
	install -d $(MANDIR)
	install -m 644 wxfirstwork.1 $(MANDIR)/wxfirstwork.1

clean:
	rm -rf $(BUILD_DIR) $(TARGET) $(TEST_TARGET)

-include $(ALL_DEPS)
