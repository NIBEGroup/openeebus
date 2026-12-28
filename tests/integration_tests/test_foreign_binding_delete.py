"""
Foreign binding delete integration test — one heat pump, two HEMS.

The heat pump (CS LPC server) trusts two HEMS. The first HEMS is the legitimate controller: it binds to the
load control feature of the heat pump and writes power limits. A feature can only have one binding, so the second
HEMS, which connects later, has none.

A peer must not be able to delete the binding of another peer. The second HEMS sends binding deletes that name the
bindings of the first HEMS as the ones to delete, with the `raw` CLI command (it only exists in the builds made for
the integration tests). The addresses are taken from the bind requests the first HEMS sent. The bindings of the first
HEMS have to survive, so that its writes still reach the heat pump.

Scenarios:
  1. The first HEMS writes a power limit: the heat pump receives it (baseline, shows that the binding works)
  2. The second HEMS sends the forged binding delete: the heat pump answers it without removing the binding
  3. The first HEMS writes a power limit again: the heat pump still receives it
"""

import time
from contextlib import ExitStack

import pytest

from _spine_datagrams import binding_addresses, device_of, forged_binding_delete, send_raw
from conftest import (
    NodeProcess,
    HP_BINARY, HP_PORT,
    HEMS_BINARY, HEMS_PORT, HEMS2_PORT,
    SHIP_CONNECTED_MARKER, NODES_CONNECT_TIMEOUT, UC_READY_TIMEOUT,
    DEFAULT_PROPAGATION,
    require_binaries,
)

_LPC_READY_MARKER = "EG LPC Failsafe Active Power Limit received"

# The second HEMS gets another serial number, so that the two have different SPINE device addresses
# ("d:_n:<vendor>_<serial number>")
_ATTACKER_SERIAL = "987654321"
_ATTACKER_DEVICE = f"d:_n:OpenEEBUS_{_ATTACKER_SERIAL}"


@pytest.fixture(scope="module")
def nodes_foreign_delete(test_identities):
    """Start HP + first HEMS, wait until the first HEMS controls the heat pump, then start the second HEMS."""
    require_binaries()
    ids = test_identities
    with ExitStack() as stack:
        hp = stack.enter_context(NodeProcess(
            HP_BINARY, HP_PORT, ids.hems.ski,
            ids.heat_pump.certificate, ids.heat_pump.key,
        ))
        # The heat pump also trusts the second HEMS, which starts later
        hp.send(f"remote add {ids.second_hems.ski}")
        assert hp.wait_for(f"Remote {ids.second_hems.ski} registration requested", NODES_CONNECT_TIMEOUT), "HP: remote add not confirmed"
        victim = stack.enter_context(NodeProcess(
            HEMS_BINARY, HEMS_PORT, ids.heat_pump.ski,
            ids.hems.certificate, ids.hems.key,
        ))
        assert hp.wait_for(SHIP_CONNECTED_MARKER, NODES_CONNECT_TIMEOUT), "HP: SHIP connection timeout"
        assert victim.wait_for(SHIP_CONNECTED_MARKER, NODES_CONNECT_TIMEOUT), "HEMS: SHIP connection timeout"
        assert victim.wait_for(_LPC_READY_MARKER, UC_READY_TIMEOUT), "HEMS: LPC not ready"

        attacker = stack.enter_context(NodeProcess(
            HEMS_BINARY, HEMS2_PORT, ids.heat_pump.ski,
            ids.second_hems.certificate, ids.second_hems.key,
            mdns_service_name="openeebus-foreign-delete-second-hems",
            extra_args=("--serial", _ATTACKER_SERIAL),
        ))
        assert attacker.wait_for(SHIP_CONNECTED_MARKER, NODES_CONNECT_TIMEOUT), "second HEMS: SHIP connection timeout"
        assert attacker.wait_for("EG LPC remote entity", UC_READY_TIMEOUT) or \
            attacker.wait_for(_LPC_READY_MARKER, UC_READY_TIMEOUT), "second HEMS: LPC not ready"
        assert hp.wait_for_count(SHIP_CONNECTED_MARKER, 2, NODES_CONNECT_TIMEOUT), "HP: second connection timeout"
        yield hp, victim, attacker


def _write_limit_reaches_heat_pump(hp, hems, watts):
    pos_hp = hp.line_count()
    hems.send(f"eg_lpc set power_limit {watts} PT0S true")
    return hp.wait_for_new("CS LPC Power Limit received", pos_hp, DEFAULT_PROPAGATION)


def test_first_hems_controls_the_heat_pump(nodes_foreign_delete):
    hp, victim, _ = nodes_foreign_delete
    assert _write_limit_reaches_heat_pump(hp, victim, 7000), "baseline: the heat pump did not get the limit"


def test_binding_survives_a_delete_from_another_device(nodes_foreign_delete, test_identities):
    hp, victim, attacker = nodes_foreign_delete

    bindings = binding_addresses(victim)
    assert bindings, "the first HEMS did not ask for any binding"

    # The attacker deletes every binding of the first HEMS, with the address of the first HEMS as the client
    for client_address, server_address in bindings:
        datagram = forged_binding_delete(_ATTACKER_DEVICE, device_of(server_address), client_address, server_address)
        send_raw(attacker, test_identities.heat_pump.ski, datagram)

    # The raw command prints when the datagram is sent: give the heat pump time to handle it before the next write
    time.sleep(DEFAULT_PROPAGATION)

    assert _write_limit_reaches_heat_pump(hp, victim, 6500), \
        "the binding of the first HEMS was deleted by the second HEMS"
