#include <cstdint>
#include <iostream>
#include <memory>

class Led {
public:
    explicit Led(uint8_t pin) : pin_(pin) {}
    void toggle() { on_ = !on_; }
    bool isOn() const { return on_; }
    uint8_t pin() const { return pin_; }

private:
    uint8_t pin_;
    bool on_{false};
};

int main()
{
    auto led = std::make_unique<Led>(13);
    led->toggle();
    std::cout << "LED " << static_cast<int>(led->pin()) << (led->isOn() ? " on" : " off") << '\n';
    return 0;
}
