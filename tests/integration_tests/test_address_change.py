"""
Address change test.

The heat_pump gets another IPv4 address while its SHIP service stays registered, as after a new DHCP lease. The hems
keeps running and has to reconnect to the new address, after which SPINE data has to flow again.

Each node runs in a Docker container with an Avahi daemon of its own, because the address of a node cannot be changed
when both run on the same host. The demos are built in the image with OPTION_MDNS_USE_AVAHI_CLIENT, so the binaries of
the build directory are not used. The tests are skipped where Docker is not available.
"""

import ipaddress
import json
import os
import shutil
import subprocess
import tempfile
import time
import uuid
from contextlib import ExitStack
from pathlib import Path

import pytest

from conftest import (
    HEMS_PORT,
    HP_PORT,
    NODES_CONNECT_TIMEOUT,
    NodeProcess,
    ROOT,
    SHIP_CONNECTED_MARKER,
    UC_READY_TIMEOUT,
)

SHIP_DISCONNECTED_MARKER = "Remote SKI disconnected"
UC_READY_MARKER          = "EG LPC Failsafe Active Power Limit received"
RECONNECT_TIMEOUT        = 180.0
DATA_TIMEOUT             = 10.0

# The address and SRV records of a host that is away expire after 120 seconds, its service (PTR record) after 75 minutes
RECORDS_EXPIRED = 135.0

_NAME_PREFIX = f"{os.environ.get('EEBUS_INTEGRATION_INSTANCE', 'openeebus')}-{uuid.uuid4().hex[:8]}"
_IMAGE       = f"{_NAME_PREFIX}-image"
_NETWORK     = f"{_NAME_PREFIX}-network"

_DOCKERFILE = ROOT / "tests" / "integration_tests" / "address_change" / "Dockerfile"

# A connection to an address that is gone ends when the TCP retransmissions are given up, which takes about a quarter
# of an hour by default. This makes it a few seconds and changes nothing else.
_TCP_RETRIES = 5


def _docker(*args: str) -> str:
    result = subprocess.run(["docker", *args], capture_output=True, check=False)
    assert result.returncode == 0, f"docker {args[0]} failed: {result.stderr.decode(errors='replace')}"
    return result.stdout.decode()


def _is_docker_available() -> bool:
    if shutil.which("docker") is None:
        return False
    return subprocess.run(["docker", "info"], capture_output=True, check=False).returncode == 0


def _build_image() -> None:
    # Only the sources, the working tree can hold large build directories
    with tempfile.TemporaryDirectory() as context:
        for name in ("CMakeLists.txt", "sources.cmake"):
            shutil.copy(ROOT / name, context)
        for name in ("src", "examples"):
            shutil.copytree(ROOT / name, Path(context) / name)
        _docker("build", "--quiet", "--tag", _IMAGE, "--file", str(_DOCKERFILE), context)


@pytest.fixture(scope="module")
def network():
    """Build the image of the nodes and create a network that only they are in."""
    if not _is_docker_available():
        pytest.skip("Docker is not available")

    _build_image()
    try:
        _docker("network", "create", "--internal", _NETWORK)
        try:
            yield _NETWORK
        finally:
            _docker("network", "rm", _NETWORK)
    finally:
        _docker("image", "rm", _IMAGE)


class Container:
    """A container with an Avahi daemon, in which a demo is run."""

    def __init__(self, name: str, network: str):
        self.name = f"{_NAME_PREFIX}-{name}"
        _docker(
            "run", "--detach", "--name", self.name, "--hostname", name, "--network", network,
            "--cap-add", "NET_ADMIN", "--sysctl", f"net.ipv4.tcp_retries2={_TCP_RETRIES}",
            # Without it, a second address of the subnet is removed along with the first one
            "--sysctl", "net.ipv4.conf.all.promote_secondaries=1", _IMAGE,
        )

    def __enter__(self):
        return self

    def __exit__(self, exc_type, exc_value, traceback):
        _docker("rm", "--force", self.name)

    def run(self, *command: str) -> str:
        return _docker("exec", self.name, *command)

    def interface(self) -> ipaddress.IPv4Interface:
        info = json.loads(self.run("ip", "-json", "-4", "address", "show", "dev", "eth0"))[0]["addr_info"][0]
        return ipaddress.ip_interface(f"{info['local']}/{info['prefixlen']}")


class ContainerNode(NodeProcess):
    """Manages a demo that runs in a container."""

    def __init__(self, container: Container, binary: str, port: int, remote_ski: str, identity, role: str):
        for path, target in ((identity.certificate, "/node.crt"), (identity.key, "/node.key")):
            _docker("cp", path, f"{container.name}:{target}")

        fd, self.log_path = tempfile.mkstemp(suffix=".log")
        self._log_fd = os.fdopen(fd, "w")
        self.proc = subprocess.Popen(
            [
                "docker", "exec", "--interactive", container.name,
                "stdbuf", "-oL", f"/build/{binary}", str(port), remote_ski, "/node.crt", "/node.key", role,
            ],
            stdin=subprocess.PIPE,
            stdout=self._log_fd,
            stderr=self._log_fd,
        )


class Setup:
    """The heat_pump as SHIP server and the hems as SHIP client.

    With these roles only the hems dials. In the "auto" role the heat_pump would dial as well and restore the
    connection from its side, as the address of the hems does not change.
    """

    def __init__(self, network: str, identities):
        self._identities = identities
        with ExitStack() as stack:
            self.hp_container   = stack.enter_context(Container("heat-pump", network))
            self.hems_container = stack.enter_context(Container("hems", network))
            self.hp   = stack.enter_context(self.start_hp())
            self.hems = stack.enter_context(ContainerNode(
                self.hems_container, "hems", HEMS_PORT, identities.heat_pump.ski, identities.hems, "client",
            ))
            self._stack = stack.pop_all()

    def __enter__(self):
        return self

    def __exit__(self, exc_type, exc_value, traceback):
        # Shown by pytest if the test failed
        for name, node in (("heat_pump", self.hp), ("hems", self.hems)):
            print(f"--- {name} log ---\n{''.join(node.log_lines()[-60:])}")
        self._stack.close()

    def start_hp(self) -> ContainerNode:
        return ContainerNode(
            self.hp_container, "heat_pump", HP_PORT, self._identities.hems.ski, self._identities.heat_pump, "server",
        )

    def wait_connected(self, hems_pos: int, timeout: float) -> None:
        assert self.hems.wait_for_new(SHIP_CONNECTED_MARKER, hems_pos, timeout), "hems: SHIP connection timeout"
        assert self.hems.wait_for_new(UC_READY_MARKER, hems_pos, UC_READY_TIMEOUT), "hems: no SPINE data received"

    def exchange_power_limit(self, value: int) -> None:
        """The hems writes the limit to the heat_pump, which notifies the hems of its new value."""
        pos_hp   = self.hp.line_count()
        pos_hems = self.hems.line_count()
        self.hems.send(f"eg_lpc set power_limit {value} PT0S true")
        marker = f"LPC Power Limit received {value}W"
        assert self.hp.wait_for_new(f"CS {marker}", pos_hp, DATA_TIMEOUT), "heat_pump: limit not received"
        assert self.hems.wait_for_new(f"EG {marker}", pos_hems, DATA_TIMEOUT), "hems: new limit not received"

    def connected_address(self) -> str:
        """The address of the heat_pump that the hems is connected to."""
        peer = self.hems_container.run("ss", "-Htn", "state", "established", f"dport = :{HP_PORT}").split()[-1]
        return peer.rsplit(":", 1)[0]


@pytest.fixture
def setup(network, test_identities):
    with Setup(network, test_identities) as setup:
        setup.wait_connected(0, NODES_CONNECT_TIMEOUT)
        yield setup


def _change_address(container: Container, add_first: bool, gap: float) -> str:
    old = container.interface()
    new = ipaddress.ip_interface(f"{old.network.broadcast_address - 1}/{old.network.prefixlen}")
    add    = ("ip", "address", "add", str(new), "broadcast", "+", "dev", "eth0")
    remove = ("ip", "address", "del", str(old), "dev", "eth0")
    for command in ((add, remove) if add_first else (remove, add)):
        container.run(*command)
        time.sleep(gap if command is remove else 1.0)
    return str(new.ip)


@pytest.mark.parametrize("add_first, gap", [
    pytest.param(False, 1.0, id="remove_then_add"),
    pytest.param(True, 1.0, id="add_then_remove"),
    pytest.param(False, RECORDS_EXPIRED, id="add_after_records_expired"),
])
def test_client_reconnects_to_changed_address(setup, add_first, gap):
    setup.exchange_power_limit(7000)
    assert setup.connected_address() == str(setup.hp_container.interface().ip)

    browse = subprocess.Popen(
        ["docker", "exec", setup.hems_container.name, "stdbuf", "-oL", "avahi-browse", "--parsable", "_ship._tcp"],
        stdout=subprocess.PIPE,
        text=True,
    )
    pos         = setup.hems.line_count()
    new_address = _change_address(setup.hp_container, add_first, gap)

    # The hems notices the loss with its next heartbeat
    assert setup.hems.wait_for_new(SHIP_DISCONNECTED_MARKER, pos, RECONNECT_TIMEOUT), "The connection was not lost"
    setup.wait_connected(pos, RECONNECT_TIMEOUT)

    assert setup.connected_address() == new_address
    setup.exchange_power_limit(8000)

    # The point of the test: the service was there all the time, only its address changed
    browse.terminate()
    events = browse.communicate(timeout=10)[0].splitlines()
    assert any(event.startswith("+") for event in events)
    assert not any(event.startswith("-") for event in events), f"The service was withdrawn: {events}"


def test_client_reconnects_after_service_was_withdrawn(setup):
    pos = setup.hems.line_count()
    setup.hp.stop()
    assert setup.hems.wait_for_new(SHIP_DISCONNECTED_MARKER, pos, RECONNECT_TIMEOUT), "The connection was not lost"

    with setup.start_hp() as setup.hp:
        setup.wait_connected(pos, NODES_CONNECT_TIMEOUT)
        setup.exchange_power_limit(9000)
