/*
 * Copyright 2025 NIBE AB
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
#include "src/ship/mdns/mdns_dns/mdns_dns_name.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "tests/unit_tests/ship/mdns/mdns_dns/mdns_dns_packet.h"

using namespace mdns_dns_test;

namespace {

// A name that is spelled out in a packet of its own
Bytes NameBytes(const std::string& name) {
  Bytes b;
  PutName(b, name);
  return b;
}

}  // namespace

TEST(MdnsDnsNameTest, ToTextMeasuresAndWrites) {
  const Bytes msg        = NameBytes("myhost.local");
  const MdnsDnsName name = NameAt(msg);

  size_t len = 0;
  EXPECT_TRUE(MdnsDnsNameToText(&name, nullptr, 0, &len));
  EXPECT_EQ(len, 12u);

  char out[13];
  EXPECT_TRUE(MdnsDnsNameToText(&name, out, sizeof(out), &len));
  EXPECT_STREQ(out, "myhost.local");
  EXPECT_EQ(len, 12u);

  // One byte short of the NUL
  char small[12];
  EXPECT_FALSE(MdnsDnsNameToText(&name, small, sizeof(small), nullptr));
}

TEST(MdnsDnsNameTest, ToTextRejectsMalformedAndTooLongNames) {
  const std::string label(60, 'h');
  const Bytes too_long        = NameBytes(label + "." + label + "." + label + "." + label + "." + label);
  const MdnsDnsName long_name = NameAt(too_long);
  EXPECT_FALSE(MdnsDnsNameToText(&long_name, nullptr, 0, nullptr));

  Bytes loop;
  PutPointer(loop, 0);
  const MdnsDnsName loop_name = NameAt(loop);
  EXPECT_FALSE(MdnsDnsNameToText(&loop_name, nullptr, 0, nullptr));

  Bytes truncated = NameBytes("myhost.local");
  truncated.resize(truncated.size() - 3);
  const MdnsDnsName truncated_name = NameAt(truncated);
  EXPECT_FALSE(MdnsDnsNameToText(&truncated_name, nullptr, 0, nullptr));
}

TEST(MdnsDnsNameTest, FirstLabelKeepsTheDotsOfALabel) {
  Bytes msg;
  PutLabel(msg, "Heat pump v1.2");
  PutName(msg, "_ship._tcp.local");
  const MdnsDnsName name = NameAt(msg);

  const MdnsDnsLabel label = MdnsDnsNameFirstLabel(&name);
  ASSERT_NE(label.data, nullptr);
  EXPECT_EQ(std::string(reinterpret_cast<const char*>(label.data), label.len), "Heat pump v1.2");
}

TEST(MdnsDnsNameTest, FirstLabelRejectsTheRootAndMalformedNames) {
  const Bytes root            = {0};
  const MdnsDnsName root_name = NameAt(root);
  EXPECT_EQ(MdnsDnsNameFirstLabel(&root_name).data, nullptr);

  const Bytes reserved            = {0x40, 'a'};  // a label type that is not used
  const MdnsDnsName reserved_name = NameAt(reserved);
  EXPECT_EQ(MdnsDnsNameFirstLabel(&reserved_name).data, nullptr);

  const Bytes overrun            = {9, 'a'};
  const MdnsDnsName overrun_name = NameAt(overrun);
  EXPECT_EQ(MdnsDnsNameFirstLabel(&overrun_name).data, nullptr);
}

TEST(MdnsDnsNameTest, EqualsComparesLabelByLabelThroughPointers) {
  // "myhost.local" at offset 0, then "other" + a pointer to its "local" label, which starts at offset 7
  Bytes msg              = NameBytes("myhost.local");
  const size_t other_pos = msg.size();
  PutLabel(msg, "other");
  PutPointer(msg, 7);

  const MdnsDnsName myhost = NameAt(msg, 0);
  EXPECT_TRUE(MdnsDnsNameEquals(&myhost, "myhost.local"));
  EXPECT_FALSE(MdnsDnsNameEquals(&myhost, "myhost.loca"));
  EXPECT_FALSE(MdnsDnsNameEquals(&myhost, "myhost.local.x"));
  EXPECT_FALSE(MdnsDnsNameEquals(&myhost, "myhos.local"));

  const MdnsDnsName other = NameAt(msg, other_pos);
  EXPECT_TRUE(MdnsDnsNameEquals(&other, "other.local"));
}

TEST(MdnsDnsNameTest, EqualsIgnoresTheCaseOfAsciiLetters) {
  const Bytes msg        = NameBytes("MyHost.LOCAL");
  const MdnsDnsName name = NameAt(msg);

  EXPECT_TRUE(MdnsDnsNameEquals(&name, "myhost.local"));
  EXPECT_TRUE(MdnsDnsNameEquals(&name, "MYHOST.local"));
  EXPECT_TRUE(MdnsDnsNameEquals(&name, "MyHost.LOCAL"));
  EXPECT_FALSE(MdnsDnsNameEquals(&name, "myhosu.local"));
}

TEST(MdnsDnsNameTest, IsInstanceOfIgnoresTheCaseOfTheServiceName) {
  const Bytes msg        = NameBytes("Demo._SHIP._Tcp.LOCAL");
  const MdnsDnsName name = NameAt(msg);

  EXPECT_TRUE(MdnsDnsNameIsInstanceOf(&name, "_ship._tcp.local"));
  EXPECT_FALSE(MdnsDnsNameIsInstanceOf(&name, "_printer._tcp.local"));
}

TEST(MdnsDnsNameTest, IsInstanceOfNeedsOneInstanceLabelAndTheWholeServiceName) {
  const Bytes demo            = NameBytes("Demo._ship._tcp.local");
  const MdnsDnsName demo_name = NameAt(demo);
  EXPECT_TRUE(MdnsDnsNameIsInstanceOf(&demo_name, "_ship._tcp.local"));
  EXPECT_FALSE(MdnsDnsNameIsInstanceOf(&demo_name, "_ship._udp.local"));
  EXPECT_FALSE(MdnsDnsNameIsInstanceOf(&demo_name, "_ship._tcp"));

  // A dot inside the instance label is no label separator
  Bytes dotted;
  PutLabel(dotted, "Heat pump v1.2");
  PutName(dotted, "_ship._tcp.local");
  const MdnsDnsName dotted_name = NameAt(dotted);
  EXPECT_TRUE(MdnsDnsNameIsInstanceOf(&dotted_name, "_ship._tcp.local"));

  const Bytes printer            = NameBytes("Demo._printer._tcp.local");
  const MdnsDnsName printer_name = NameAt(printer);
  EXPECT_FALSE(MdnsDnsNameIsInstanceOf(&printer_name, "_ship._tcp.local"));

  // Without an instance label the service name itself is not an instance
  const Bytes service            = NameBytes("_ship._tcp.local");
  const MdnsDnsName service_name = NameAt(service);
  EXPECT_FALSE(MdnsDnsNameIsInstanceOf(&service_name, "_ship._tcp.local"));

  const Bytes root            = {0};
  const MdnsDnsName root_name = NameAt(root);
  EXPECT_FALSE(MdnsDnsNameIsInstanceOf(&root_name, "_ship._tcp.local"));
}

TEST(MdnsDnsNameTest, IsInstanceOfFollowsPointersAndRejectsMalformedNames) {
  // "_ship._tcp.local" at offset 0, then "Demo" + a pointer to it
  Bytes msg                 = NameBytes("_ship._tcp.local");
  const size_t instance_pos = msg.size();
  PutLabel(msg, "Demo");
  PutPointer(msg, 0);
  const MdnsDnsName instance = NameAt(msg, instance_pos);
  EXPECT_TRUE(MdnsDnsNameIsInstanceOf(&instance, "_ship._tcp.local"));

  // A pointer in place of the instance label leads to one
  Bytes via_pointer        = msg;
  const size_t pointer_pos = via_pointer.size();
  PutPointer(via_pointer, instance_pos);
  const MdnsDnsName pointed = NameAt(via_pointer, pointer_pos);
  EXPECT_TRUE(MdnsDnsNameIsInstanceOf(&pointed, "_ship._tcp.local"));

  const Bytes reserved            = {0x40, 'a'};  // a label type that is not used
  const MdnsDnsName reserved_name = NameAt(reserved);
  EXPECT_FALSE(MdnsDnsNameIsInstanceOf(&reserved_name, "_ship._tcp.local"));

  const Bytes overrun            = {9, 'a'};
  const MdnsDnsName overrun_name = NameAt(overrun);
  EXPECT_FALSE(MdnsDnsNameIsInstanceOf(&overrun_name, "_ship._tcp.local"));
}

TEST(MdnsDnsNameTest, EveryFunctionRejectsReservedLabelTypes) {
  // 0x41 and 0x81 are label types that are not used, although the packet has as many bytes after them as the byte says,
  // so only the type is wrong
  for (const uint8_t reserved : {0x41, 0x81}) {
    Bytes msg(1, reserved);
    msg.insert(msg.end(), reserved, 'a');
    msg.push_back(0);
    const MdnsDnsName name = NameAt(msg);

    EXPECT_FALSE(MdnsDnsNameToText(&name, nullptr, 0, nullptr)) << static_cast<int>(reserved);

    EXPECT_EQ(MdnsDnsNameFirstLabel(&name).data, nullptr) << static_cast<int>(reserved);
    EXPECT_FALSE(MdnsDnsNameEquals(&name, std::string(reserved, 'a').c_str())) << static_cast<int>(reserved);
    EXPECT_EQ(MdnsDnsNameGetWireSize(&name), 0u) << static_cast<int>(reserved);
  }
}

TEST(MdnsDnsNameTest, WireSizeEndsAtTheRootOrAPointerAndRejectsMalformedNames) {
  const Bytes msg        = NameBytes("ab.cd");
  const MdnsDnsName name = NameAt(msg);
  EXPECT_EQ(MdnsDnsNameGetWireSize(&name), msg.size());

  Bytes with_pointer;
  PutLabel(with_pointer, "ab");
  PutPointer(with_pointer, 0);
  const MdnsDnsName pointer_name = NameAt(with_pointer);
  EXPECT_EQ(MdnsDnsNameGetWireSize(&pointer_name), with_pointer.size());

  // A pointer that is cut off, and a label that runs past the end
  Bytes cut = with_pointer;
  cut.pop_back();
  const MdnsDnsName cut_name = NameAt(cut);
  EXPECT_EQ(MdnsDnsNameGetWireSize(&cut_name), 0u);

  Bytes short_label = msg;
  short_label.resize(short_label.size() - 3);
  const MdnsDnsName short_name = NameAt(short_label);
  EXPECT_EQ(MdnsDnsNameGetWireSize(&short_name), 0u);
}

TEST(MdnsDnsNameTest, EveryFunctionFollowsTenPointersAndRejectsEleven) {
  // "ab" at offset 0, then pointers that each lead to the one before
  Bytes msg = NameBytes("ab");
  std::vector<size_t> pointer_pos;
  for (int i = 0; i < 11; i++) {
    pointer_pos.push_back(msg.size());
    PutPointer(msg, i == 0 ? 0 : static_cast<uint16_t>(pointer_pos[i - 1]));
  }

  for (int jumps = 1; jumps <= 11; jumps++) {
    const MdnsDnsName name = NameAt(msg, pointer_pos[jumps - 1]);
    const bool follows     = (jumps <= 10);

    EXPECT_EQ(MdnsDnsNameToText(&name, nullptr, 0, nullptr), follows) << jumps;
    EXPECT_EQ(MdnsDnsNameFirstLabel(&name).data != nullptr, follows) << jumps;
    EXPECT_EQ(MdnsDnsNameEquals(&name, "ab"), follows) << jumps;
  }
}
