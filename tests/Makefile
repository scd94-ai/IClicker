BUILD := ../build/host
CPPFLAGS += -Ifakes -I../Core/Inc -I../PROJECT
WARN := -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror
OBJS := $(BUILD)/test_bringup.o $(BUILD)/bringup.o $(BUILD)/debug.o

.PHONY: test
test: $(BUILD)/test_bringup
	$<

$(BUILD)/test_bringup: $(OBJS)
	$(CXX) $(LDFLAGS) $^ -o $@

$(BUILD)/%.o: %.c | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -std=c11 -MMD -MP -c $< -o $@

$(BUILD)/bringup.o: ../PROJECT/bringup.c | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -std=c11 -MMD -MP -c $< -o $@

$(BUILD)/debug.o: ../PROJECT/debug.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(WARN) -std=c++20 -MMD -MP -c $< -o $@

$(BUILD):
	mkdir -p $@

-include $(OBJS:.o=.d)
