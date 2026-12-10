#include <UI/UIInputField.h>
#include <utility>

UIInputField::PlatformInputHandler& UIInputField::platformInputHandler() {
    static PlatformInputHandler handler;
    return handler;
}

void UIInputField::setPlatformInputHandler(PlatformInputHandler handler) {
    platformInputHandler() = std::move(handler);
}
