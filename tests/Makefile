BUILD := ../build/host
CPPFLAGS += -Ifakes -I../Core/Inc -I../PROJECT
WARN := -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror
COMMON := $(BUILD)/bringup.o $(BUILD)/debug.o $(BUILD)/radio.o
TESTS := $(BUILD)/test_bringup $(BUILD)/test_radio

.PHONY: test
test: $(TESTS)
	$(BUILD)/test_bringup
	$(BUILD)/test_radio

$(TESTS): %: %.o $(COMMON)
	$(CXX) $(LDFLAGS) $^ -o $@

vpath %.c ../PROJECT
$(BUILD)/%.o: %.c | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -std=c11 -MMD -MP -c $< -o $@

$(BUILD)/debug.o: ../PROJECT/debug.cpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(WARN) -std=c++20 -MMD -MP -c $< -o $@

$(BUILD):
	mkdir -p $@

-include $(COMMON:.o=.d) $(addsuffix .d,$(TESTS))
