#include "menu.h"
#include "admin.h"

int main(void)
{
    FlightSystem *system = initFlightSystem();
    if (system == NULL) {
        fputs("航班系统初始化失败。\n", stderr);
        return EXIT_FAILURE;
    }

    moco_data(system);
    main_menu(system);

    flight_list_destroy(system);
    free(system->flights);
    free(system);
    return EXIT_SUCCESS;
}
