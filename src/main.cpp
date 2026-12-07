#include "app/AppController.hpp"

namespace {

ets::AppController controller;

}  // namespace

extern "C" void app_main(void) {
    controller.start();
}
