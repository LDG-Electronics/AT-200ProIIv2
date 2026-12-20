#include "events.h"
#include "flags.h"
#include "os/serial_port.h"
#include "os/shell/shell_command_processor.h"
#include "relays.h"
#include <string.h>

/* ************************************************************************** */

void set_relays_to_max(void) {
    relays_t relays = read_current_relays();

    relays.inds = MAX_INDUCTORS;
    relays.caps = MAX_CAPACITORS;
    if (put_relays(relays) == -1) {
        // TODO: what do we do on relayerror?
    }
}

void sh_relays(int argc, char **argv) {
    relays_t relays = read_current_relays();
    uint8_t antenna;
    switch (argc) {
    case 1: // usage
        println("relays set <caps|inds|z|ant> <value>");
        println("relays setall <caps> <inds> <z>");
        println("relays <get|cup|cdn|lup|ldn|bypass|max>");
        return;
    case 2:
        if (!strcmp(argv[1], "get")) {
            print_relays(relays);
            println("");
            return;
        } else if (!strcmp(argv[1], "cup")) {
            capacitor_increment();
        } else if (!strcmp(argv[1], "cdn")) {
            capacitor_decrement();
        } else if (!strcmp(argv[1], "lup")) {
            inductor_increment();
        } else if (!strcmp(argv[1], "ldn")) {
            inductor_decrement();
        } else if (!strcmp(argv[1], "bypass")) {
            set_bypass_on();
        } else if (!strcmp(argv[1], "max")) {
            set_relays_to_max();
        } else {
            break;
        }

        print_relays(read_current_relays());
        println("");
        return;
    case 4: // relays set <caps|inds|z|ant> <value>
        if (!strcmp(argv[1], "set")) {
            if (!strcmp(argv[2], "caps") || !strcmp(argv[2], "c")) {
                if (!parse_relay_code(argv[3], MAX_CAPACITORS, &relays.caps)) break;
                put_relays(relays);
            } else if (!strcmp(argv[2], "inds") || !strcmp(argv[2], "l")) {
                if (!parse_relay_code(argv[3], MAX_INDUCTORS, &relays.inds)) break;
                put_relays(relays);
            } else if (!strcmp(argv[2], "z")) {
                if (!parse_relay_code(argv[3], 1, &relays.z)) break;
                set_hiloz(relays.z);
            } else if (!strcmp(argv[2], "ant") || !strcmp(argv[2], "a")) {
                if (!parse_relay_code(argv[3], NUM_OF_ANTENNA_PORTS - 1, &antenna)) break;
                set_antenna(antenna);
            } else {
                break;
            }
            print_relays(read_current_relays());
            println("");
            return;
        }
        break;
    case 5: // relays setall <caps> <inds> <z>
        if (!strcmp(argv[1], "setall") &&
            parse_relay_code(argv[2], MAX_CAPACITORS, &relays.caps) &&
            parse_relay_code(argv[3], MAX_INDUCTORS, &relays.inds) &&
            parse_relay_code(argv[4], 1, &relays.z)) {
            put_relays(relays);
            print_relays(read_current_relays());
            println("");
            return;
        }
        break;

    default:
        break;
    }

    println("invalid arguments");
    return;
}