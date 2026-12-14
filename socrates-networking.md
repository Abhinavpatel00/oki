# Socrates — Networking

**Goal:** By the end, you can explain how a packet travels from your machine to a server, address and route it yourself on paper, and diagnose a broken connection with the right tool.

**Status legend:** `[ ]` untouched, `[~]` current, `[x]` mastered, `[!]` needs review

## Modules

- **M1 — Packets & Layers:** Why data is chopped up and wrapped, and what each layer adds.
- **M2 — Addressing:** IP addresses, subnets, CIDR, and who-is-on-my-network.
- **M3 — Local delivery:** Ethernet frames, MAC addresses, switches, and ARP.
- **M4 — Routing:** Gateways, routing tables, and hops across the internet.
- **M5 — Naming & setup:** DNS and DHCP — turning names and empty machines into reachable ones.
- **M6 — Transport:** TCP vs UDP, ports, and connections.
- **M7 — NAT & Firewalls:** Private addresses, translation, and what blocks what.
- **M8 — Diagnostics:** Ping, traceroute, DNS lookups, and packet capture to prove what's broken.

## Items

### M1 — Packets & Layers
- [~] M1.1 Split a message into packets and wrap each in headers for its layer
  - Gate: explain why splitting/wrapping exists, predict what breaks if a header is removed, measure by naming a capture/inspection tool (e.g. Wireshark/tcpdump)
- [ ] M1.2 Map the TCP/IP layers (link, internet, transport, application) to real protocols
  - Gate: explain each layer's job in own words, predict which layer a given protocol belongs to before checking, measure by naming where you'd verify it (packet capture / `ss`)
- [ ] M1.3 Calculate overhead: payload vs header bytes on the wire
  - Gate: explain overhead cost, predict total wire size for a given payload, measure with a capture or `ping` size test

### M2 — Addressing
- [ ] M2.1 Read an IPv4 address and identify network vs host bits given a CIDR prefix
  - Gate: explain bits in own words, predict network/broadcast for a new address, measure by checking `ip addr` output
- [ ] M2.2 Subnet: find range, broadcast, and usable hosts for a CIDR block
  - Gate: explain subnetting math, predict usable count for a new prefix, measure by checking `ipcalc`/`ip route`
- [ ] M2.3 Decide same-subnet vs remote by masking both addresses
  - Gate: explain the AND-mask test, predict same/remote for a new pair, measure by checking `ip route get`
- [ ] M2.4 Distinguish private, public, and loopback ranges
  - Gate: explain why private ranges exist, predict reachability of a private address from the internet, measure by checking `ip addr` / RFC1918 ranges

### M3 — Local Delivery
- [ ] M3.1 Use MAC addresses and frames to deliver on one link
  - Gate: explain MAC vs IP job, predict when MAC changes on a hop, measure by reading `ip neigh` / a capture
- [ ] M3.2 Explain switches: learn MACs, forward only to the right port
  - Gate: explain learning/flooding, predict unknown-destination behavior, measure by naming switch table / capture evidence
- [ ] M3.3 Use ARP to resolve an on-link IP to a MAC
  - Gate: explain ARP request/reply, predict cache behavior, measure with `ip neigh` / `arping`

### M4 — Routing
- [ ] M4.1 Send off-subnet traffic to the default gateway
  - Gate: explain gateway role, predict destination MAC for off-subnet traffic, measure with `ip route` / `ip route get`
- [ ] M4.2 Follow a routing table: longest-prefix match, step by step
  - Gate: explain longest-prefix match, predict next hop for a new destination IP, measure with `ip route get`
- [ ] M4.3 Trace hops: TTL expiry and ICMP Time Exceeded power-by-hop replies
  - Gate: explain TTL countdown, predict what `traceroute` shows at hop N, measure with `traceroute` / `mtr`

### M5 — Naming & Setup
- [ ] M5.1 Resolve a name with DNS (cache → resolver → authoritative)
  - Gate: explain the lookup chain, predict which step answers a cached name, measure with `dig` / `getent hosts`
- [ ] M5.2 Get an address automatically with DHCP DORA
  - Gate: explain Discover/Offer/Request/Ack, predict what a machine has after each step, measure with `dhclient` logs / `journalctl`
- [ ] M5.3 Walk the full path: name → IP → gateway → internet → server port
  - Gate: explain the whole chain in order, predict first failure point for a given symptom, measure by naming the tool at each step

### M6 — Transport
- [ ] M6.1 Choose TCP vs UDP by reliability/order needs
  - Gate: explain guarantees and costs, predict which a video call vs file transfer uses, measure by inspecting a capture / `ss`
- [ ] M6.2 Explain ports and socket addresses (`IP:port`)
  - Gate: explain port as demultiplexer, predict which port an app binds, measure with `ss -tulnp`
- [ ] M6.3 Walk TCP's three-way handshake and state per step
  - Gate: explain SYN/SYN-ACK/ACK syncing, predict state after each packet, measure with `ss` / capture timestamps

### M7 — NAT & Firewalls
- [ ] M7.1 Translate private↔public addresses with NAT at the router
  - Gate: explain NAT table mapping, predict public IP:port seen by a server, measure by checking external IP vs `ip addr`
- [ ] M7.2 Apply firewall rules: allow/deny by direction, IP, port, state
  - Gate: explain inbound vs outbound and conntrack, predict verdict for a new rule+packet pair, measure with `nft list ruleset` / `iptables -L`

### M8 — Diagnostics
- [ ] M8.1 Isolate a fault layer-by-layer: link → IP → route → DNS → port
  - Gate: explain bisecting by layer, predict first failing test for a symptom, measure by naming the exact command per layer
- [ ] M8.2 Prove it in a packet capture: request, reply, and where it dies
  - Gate: explain what to look for in tcpdump/Wireshark, predict capture signature of a refused vs dropped packet, measure by running `tcpdump`/`tshark`

## Log

| Date | Item | Evidence |
|------|------|----------|
