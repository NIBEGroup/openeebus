"""
Helpers to build and read SPINE datagrams in the EEBUS JSON form, for the tests that send their own datagrams to a
node with the `raw` CLI command (the library has to be built with OPTION_INTEGRATION_TESTS).

The EEBUS JSON form is a list of single-key objects, e.g. {"clientAddress":[{"device":"d:..."},{"entity":[1]},{"feature":3}]}.
"""

import itertools
import json
import os
import re

import pytest

# Size of the command line buffer of the demos (OPTION_CLI_BUFFER_SIZE, set by CTest)
CLI_BUFFER_SIZE = int(os.environ.get("EEBUS_CLI_BUFFER_SIZE", "200"))

RAW_SENT_MARKER = "Raw datagram sent, result 0"

# The messages of the node itself count up from 1: stay far away from them
_MSG_COUNTERS = itertools.count(900_000)

_SENDING = re.compile(r"sending (\{.*\})\s*$")


def next_msg_counter() -> int:
    return next(_MSG_COUNTERS)


def _find(obj, key):
    """Return the value of the first object with `key` in the (nested) lists and objects, or None."""
    if isinstance(obj, dict):
        if key in obj:
            return obj[key]
        for value in obj.values():
            found = _find(value, key)
            if found is not None:
                return found
    elif isinstance(obj, list):
        for item in obj:
            found = _find(item, key)
            if found is not None:
                return found
    return None


def sent_datagrams(node, command: str):
    """Yield the datagrams the node sent with the command (e.g. nodeManagementBindingRequestCall), as parsed JSON."""
    for line in node.log_lines():
        match = _SENDING.search(line)
        if match is None or command not in match.group(1):
            continue
        yield json.loads(match.group(1))


def binding_addresses(node):
    """Return (client_address, server_address) of every binding the node asked for, as in its bindingRequest calls."""
    pairs = []
    for datagram in sent_datagrams(node, "nodeManagementBindingRequestCall"):
        request = _find(datagram, "bindingRequest")
        pairs.append((_find(request, "clientAddress"), _find(request, "serverAddress")))
    return pairs


def forged_binding_delete(source_device: str, destination_device: str, client_address, server_address) -> str:
    """
    A bindingDelete call that comes from `source_device` but names `client_address`, the address of a client
    that may be another device, as the one whose binding is deleted. As compact as possible: the CLI splits on spaces.
    """
    datagram = {"datagram": [
        {"header": [
            {"specificationVersion": "1.3.0"},
            {"addressSource": [{"device": source_device}, {"entity": [0]}, {"feature": 0}]},
            {"addressDestination": [{"device": destination_device}, {"entity": [0]}, {"feature": 0}]},
            {"msgCounter": next_msg_counter()},
            {"cmdClassifier": "call"},
            {"ackRequest": True},
        ]},
        {"payload": [{"cmd": [[{"nodeManagementBindingDeleteCall": [{"bindingDelete": [
            {"clientAddress": client_address},
            {"serverAddress": server_address},
        ]}]}]]}]},
    ]}
    return json.dumps(datagram, separators=(",", ":"))


def device_of(address) -> str:
    """The device of an address in the EEBUS JSON form."""
    return _find(address, "device")


def send_raw(node, remote_ski: str, datagram: str, timeout: float = 5.0) -> None:
    """Send the datagram to the remote node with the `raw` command of `node` and wait until it is sent."""
    command = f"raw {remote_ski} {datagram}"
    if len(command) >= CLI_BUFFER_SIZE - 1:
        pytest.fail(
            f"The raw command is {len(command)} bytes, the command line of the demos holds {CLI_BUFFER_SIZE - 2}: "
            "configure with a bigger OPTION_CLI_BUFFER_SIZE"
        )
    sent = node.count_occurrences(RAW_SENT_MARKER)
    node.send(command)
    assert node.wait_for_count(RAW_SENT_MARKER, sent + 1, timeout), f"the raw datagram was not sent: {command[:120]}"
