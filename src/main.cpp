#include "App.h"
#include "Desktop.h"

int main() {
    desktop::becomeSingleInstance();   // only one Pompom on the desktop at a time
    App app;
    app.run();
    return 0;
}
