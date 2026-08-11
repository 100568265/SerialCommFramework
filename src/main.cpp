#include "serial_port.h"
#include "chassis_driver.h"

int main()
{
    setup_signals();
    ChassisDriver d("/dev/pts/2", 115200);
    if (!d.init()) return 1;
    d.run();
}