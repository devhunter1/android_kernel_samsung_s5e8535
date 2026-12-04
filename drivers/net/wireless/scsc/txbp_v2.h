/* SPDX-License-Identifier: <SPDX License Expression> */
#ifndef __SLSI_TXBP_V2_H__
#define __SLSI_TXBP_V2_H__
/*****************************************************************************
 *
 * Samsung SLSI WLAN Driver - Backpressure Transmit V2 Implementation
 *
 * This module implements a max weight scheduler for wireless packet transmission
 * which prioritizes traffic based on QoS requirements (BE, BK, VI, VO) and
 * system load conditions. The implementation uses multiple NAPI instances to
 * efficiently process packets while maintaining quality of service requirements.
 *
 * Copyright (c) 2025-2025 Samsung Electronics Co., Ltd.
 *
 ****************************************************************************/

/**
 *                                                ASCII box
 * ╔                                                                                                               ╗
 *   Bars
 *   ― ⍽ ⎸ ⎹ ␣ ─ ━ │ ┃
 *   Square Corners
 *   ┌ ┍ ┎ ┏ ┐ ┑ ┒ ┓ └ ┕ ┖ ┗ ┘ ┙ ┚ ┛
 *   Round Corners
 *   ╭ ╮ ╯ ╰ ╱ ╲ ╳
 *   Harpoons
 *   ↼ ↽ ↾ ↿ ⇀ ⇁ ⇂ ⇃ ⇋ ⇌ ⥊ ⥋ ⥌ ⥍ ⥎ ⥏ ⥐ ⥑ ⥒ ⥓ ⥔ ⥕ ⥖ ⥗ ⥘ ⥙ ⥚ ⥛ ⥜ ⥝ ⥞ ⥟ ⥠ ⥡ ⥢ ⥣ ⥤ ⥥ ⥦ ⥧ ⥨ ⥩ ⥪ ⥫ ⥬ ⥭ ⥮ ⥯
 *   Double Boxes
 *   ═ ║ ╒ ╓ ╔ ╕ ╖ ╗ ╘ ╙ ╚ ╛ ╜ ╝ ╞ ╟ ╠ ╡ ╢ ╣ ╤ ╥ ╦ ╧ ╨ ╩ ╪ ╫ ╬
 *   Dashed Boxes
 *   ┄ ┅ ┆ ┇ ┈ ┉ ┊ ┋ ╌ ╍ ╎ ╏
 *   Connectors
 *   ├ ┝ ┞ ┟ ┠ ┡ ┢ ┣ ┤ ┥ ┦ ┧ ┨ ┩ ┪ ┫ ┬ ┭ ┮ ┯ ┰ ┱ ┲ ┳ ┴ ┵ ┶ ┷ ┸ ┹ ┺ ┻ ┼ ┽ ┾ ┿ ╀ ╁ ╂ ╃ ╄ ╅ ╆ ╇ ╈ ╉ ╊ ╋
 *   Others
 *   ☐ ☑ ☒ ⫍ ⫎ ⮹ ⮽ ⺆ ⼌ ⼐ ⼕
 *   Arraws
 *   ← ↑ → ↓ ↔ ↕ ↖ ↗ ↘ ↙ ↚ ↛ ↜ ↝ ↞ ↟ ↠ ↡ ↢ ↣ ↤ ↥ ↦ ↧ ↨ ↩ ↪ ↫ ↬ ↭ ↯ ↰ ↱ ↲ ↳ ↴ ↵ ↶ ↷ ↸
 *   ↹ ↺ ↻ ⇄ ⇅ ⇆ ⇇ ⇈ ⇉ ⇊ ⇍ ⇎ ⇏ ⇐ ⇑ ⇒ ⇓ ⇔ ⇕ ⇖ ⇗ ⇘ ⇙ ⇚ ⇛ ⇜ ⇝ ⇞ ⇟ ⇠ ⇡ ⇢ ⇣ ⇤ ⇥ ⇦ ⇧ ⇨ ⇩ ⇪
 * ╚                                                                                                               ╝
 */

/**
 * 0. Ref of backpressure routing and scheduling: https://en.wikipedia.org/wiki/Backpressure_routing
 *
 * 1. Queueing structure
 *                    ╭───────────────────╮
 *                   ╭┴────────────╮     ╭┴────────────╮
 * Netdevice         │Netdevice STA│ ... │Netdevice P2P│
 *                   ╰┬────────────╯     ╰─────────────╯
 *                    ├───────────────────────────────────────────────────────╮
 *                   ╭┴─────────╮                                            ╭┴─────────╮
 * Pkt class         │Data Queue│                                            │Ctrl Queue│
 *                   ╰┬─────────╯                                            ╰┬─────────╯
 *                    ├─────────────┬─────────────┬─────────────╮             ├─────────────╮
 *                   ╭┴──────────╮ ╭┴──────────╮ ╭┴──────────╮ ╭┴──────────╮ ╭┴──────────╮ ╭┴──────────╮
 * AC / Priority ARP │Best Effort│ │Background │ │Video      │ │Voice      │ │Priority   │ │ARP        │
 *                   ╰┬──────────╯ ╰───────────╯ ╰───────────╯ ╰───────────╯ ╰───────────╯ ╰───────────╯
 *                    ├───────────────╮
 *                   ╭┴────────╮     ╭┴────────╮
 * Session           │Session 0│ ... │Session 7│
 *                   ╰─────────╯     ╰─────────╯
 *
 * 2. Service flow
 *  ╭─────────────────╮
 *  │ Packet flow: ━━ │
 *  │ ╭──────────╮    │
 *  │ │`function`│    │
 *  │ ╰──────────╯    │
 *  ╰─────────────────╯                                                             Packet from STA
 *                                                                                         ┃
 *                                                                             ╭───────────┸──────────╮ * Determine associated netdevice queue
 *                                                                             │`slsi_tx_select_queue`│   for the given packet.
 *                                                                             ╰┰──────────┰─────────┰╯   AC = Qmap / 8. Session = Qmap % 8.
 *        ┏━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━┛ DATA     ┃ EAPOL   ┃
 *        ┃ * Qmap = queue_mapping                                   ┏━━━━━━━━━━━━━━━━━━━━━┛ DHCP    ┃ ARP
 *        ┃                                                          ┃            ┏━━━━━━━━━━━━━━━━━━┛
 * ╭──────╂─────────────────────────Netdevice: STA───────────────────╂────────────╂──────╮   ╭────────────────────────────────Netdevice: P2P───────────────────────────────────────╮
 * │ ╭────╂──────────────────╮     ╭───────────────────────╮   ╭─────┸────╮ ╭─────┸────╮ │   │ ╭───────────────────────╮     ╭───────────────────────╮   ╭──────────╮ ╭──────────╮ │
 * │ │    ┃     BE           │     │          VO           │   │ Priority │ │   ARP    │ │   │ │          BE           │     │          VO           │   │ Priority │ │   ARP    │ │
 * │ │╭───┸───╮     ╭───────╮│     │╭───────╮     ╭───────╮│   │          │ │          │ │   │ │╭───────╮     ╭───────╮│     │╭───────╮     ╭───────╮│   │          │ │          │ │
 * │ ││Qmap 0 │ ... │Qmap 7 ││ ... ││Qmap 24│ ... │Qmap 31││   │ Qmap32   │ │ Qmap 33  │ │...│ ││Qmap 0 │ ... │Qmap 7 ││ ... ││Qmap 24│ ... │Qmap 31││   │ Qmap32   │ │ Qmap 33  │ │
 * │ │╰───┰───╯     ╰───────╯│     │╰───────╯     ╰───────╯│   │          │ │          │ │   │ │╰───────╯     ╰───────╯│     │╰───────╯     ╰───────╯│   │          │ │          │ │
 * │ ╰────╂──────────────────╯     ╰───────────────────────╯   ╰─────┰────╯ ╰─────┰────╯ │   │ ╰───────────────────────╯     ╰───────────────────────╯   ╰──────────╯ ╰──────────╯ │
 * ╰──────╂──────────────────────────────────────────────────────────╂────────────╂──────╯   ╰─────────────────────────────────────────────────────────────────────────────────────╯
 *        ┃                                                          ┃            ┃      ╭──────────────────╮
 *        ┃                                                          ┃            ┃      │   TX soft irq    │
 *        ┃                                                          ┃ EAPOL      ┃ ARP  │`slsi_net_hw_xmit`│
 *        ┃                                                          ┃ DHCP       ┗━━━━━━┿━━━━━━━━━┓        │
 *        ┃ DATA                                                     ┗━━━━━━━━━━━━━━━━━━━┿━━━━━━━━━┫        │
 *        ┗━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━┿━━━━━━━━━┫        │
 *                                                                                       ╰─────────╂────────╯
 *                                                                                        ┏━━━━━━━━┛
 *                                                                           ╭────────────┸────────────╮
 *                                                                           │`slsi_tx_get_packet_type`│
 *                                                                           ╰─────┰─────────────┰─────╯
 *                                                                   SLSI_DATA_PKT ┃             ┃ SLSI_CTRL_PKT
 *                     ┏━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━┛       ┏━━━━━┻━━━━━┓      * ARP flow control is done by
 *         ╭───────────┸───────────╮                                                       ┃ EAPOL     ┃ ARP    BQL using `netdev_tx_sent_queue` and
 *         │`slsi_tx_transmit_data`│                                                       ┃ DHCP  ╭───┸───╮    `netdev_tx_completed_queue`
 *         ╰───────────┰───────────╯                                                       ┃       │ BQL   ┝━━━━━━━━━━━━━━━━━━━━┓
 *                     ┃      ╭───────────────────────────────╮                            ┃       ╰───┰───╯                    ┃
 *                     ┣━━━━━━┥`slsi_tx_transmit_ap_multicast`┝━━┓                         ┃           ┃ [netdev_tx_sent_queue] ┃ [netdev_tx_completed_queue]
 *                     ┃      ╰───────────────────────────────╯  ┃                   ╭─────┸───────────┸─────╮                  ┃
 *                     ┃      ╭────────────────────────────────╮ ┃                   │`slsi_tx_transmit_ctrl`│                  ┃
 *                     ┣━━━━━━┥`slsi_tx_transmit_nan_multicast`┝━┫                   ╰───────────┰───────────╯                  ┃
 *                     ┃      ╰────────────────────────────────╯ ┃                               ┃                        ╭─────┸─────╮
 *                     ┃      ╭─────────────────────────╮        ┃                       ╭───────┸────────╮               │ Tx        │
 *                     ┗━━━━━━┥`slsi_tx_transmit_normal`┝━━━━━━━━┫                       │ HOSTIO FH_CTRL │               │ CFM / IND │
 *                            ╰─────────────────────────╯        ┃                       ╰───────┰────────╯               ╰─────┰─────╯
 *                                        ┏━━━━━━━━━━━━━━━━━━━━━━┛                               ┗━━━━━━━━━Transmission━━━━━━━━━┛
 *                            ╭───────────┸──────────╮
 *                            │`slsi_txbp_v2_enqueue`│
 *                            ╰───────────┰──────────╯
 *                                        ┠ → → → → → → → → → → → → → → → → → → → → → → → → → → → → → → → → → →╮ Collecting statistics
 *              ╭─NAPI QUEUE(NQP): STA────╂─────────────────────────────╮                                      ↓
 *              │     ┏━━━━━━━━━━━━━━━━━━━┛                             │                                      ↓
 *              │╭────╂──────────────────╮     ╭───────────────────────╮│                                      ↓
 *              ││╭───┸───╮ BE  ╭───────╮│     │╭───────╮ VO  ╭───────╮││                                      ↓
 *              │││STA    │ ... │STA    ││ ... ││STA    │ ... │STA    │││                                      ↓
 *              │││Qmap 0 │ ... │Qmap 7 ││ ... ││Qmap 24│ ... │Qmap 31│││                                      ↓
 *              ││╰───┬───╯     ╰───────╯│     │╰───────╯     ╰───────╯││                                      ↓
 *              │╰────↓──────────────────╯     ╰───────────────────────╯│                                      ↓
 *              ╰─────↓─────────────────────────────────────────────────╯                                      ↓
 *         ╭──────────┴──────────╮ * If netdevice queue is less then NAPI queue, stop the                      ↓
 *         │`netif_stop_subqueue`│   corresponding netdevice subqueue for flow control.                        ↓
 *         ╰──────────┬──────────╯   If subqueue is stopped `netif_wake_subqueue` will be                      ↓
 *                    ↓              invoked to resume service at the end of packet burst                      ↓
 *                    ↓              in `slsi_txbp_v2_maxweight_napi_poll`                                     ↓
 * ╭──────────────────┴──────────────────╮                                                                    ╭┴────────────────────────────╮
 * │`slsi_txbp_v2_add_to_scheduling_list`│                                                                    │ `slsi_txbp_v2_conf_manager` │
 * ╰──────────────────┬──────────────────╯                                                                    │ - Monitoring tput           ├ → → → → → → → →╮
 *                    ↓ * NAPI Queue entry is added to                                                        │ - NAPI cpu affinity ctrl    │                ↓
 *                    ↓   scheduling list at the end of                                                       │ - CPU freq scaling ctrl     ├ →╮             ↓
 *                    ↓   Tx softirq burst, i.e.,                                                             │ - MOD allocation for        │  ↓             ↓
 *                    ↓   !netdev_xmit_more().                                                                │   netdev / access category  │  ↓             ↓
 *              ╭← ← ←╯   Performs multiple validation checks:                                                ╰┬────────────────────────────╯  ↓             ↓
 *              ↓         - Verifies the queue isn't already submitted (prevents duplicates)                   ↓                              CPU            ↓
 *              ↓         - Verifies the queue isn't being served or deactivated                               ↓                          freq minlock       ↓
 *              ↓         - Confirms the queue isn't empty (no need to schedule empty queues)                  ↓                              ctrl           ↓
 * ╭────────────┼────────────────────────────────────────────────────────────╮                                 ↓                               ↓             ↓
 * │            ↓               scheduling_list                              │                                 ↓                               ↓             ↓
 * │ ╭───╮      ↓                                                            │                                 ↓                               ↓             ↓
 * │ │ H │  ╭ ─ ─ ─ ╮  ╭───────╮  ╭───────╮  ╭───────╮  ╭───────╮  ╭───────╮ │                                 ↓  ╭────────────────────────────┴─────────╮   ↓
 * │ │ E ├──│STA    │──┤STA    ├──┤P2P    ├──┤STA    ├──┤P2P    ├──┤STA    │ │                                 ↓  │ `slsi_txbp_v2_update_cpu_freq_policy`│   ↓
 * │ │ A │  │Qmap 0 │  │Qmap 3 │  │Qmap 2 │  │Qmap 7 │  │Qmap 24│  │Qmap 17│ │                                 ↓  │ Update cpu freq level                │   ↓
 * │ │ D │  ╰ ─ ─ ─ ╯  ╰───────╯  ╰───────╯  ╰───────╯  ╰───────╯  ╰───────╯ │                                 ↓  ╰──────────────────────────────────────╯   ↓
 * │ ╰───╯                                                                   │                                 ↓                                             ↓
 * ╰───────────────────────────────────┬─────────────────────────────────────╯                                 ↓                                             ↓
 *                                     │                                                                       ↓                                             ↓
 *   ╭──────────────╮    ╭─────────────┴──────────────╮ * It schedules napi only when                          ↓                                             ↓
 * ┏━┥`slsi_tx_done`┝━━━━┥`slsi_txbp_v2_schedule_napi`│   there is sufficient buffer space                     ↓                                             ↓
 * ┃ ╰──────────────╯    ╰─────────────┬──────────────╯   available at least as much as                        ↓                                       MOD allocation
 * ┃ * Update available buffer space   │                  would be processed by all NAPI                       ↓                                             ↓
 * ┃   by decrementing cod.            │                  instances at their polling weight                    ↓                                             ↓
 * ┃                     ╭─────────────┴──────────────╮                                                        ↓                                             ↓
 * ┃                     │ `napi_schedule` schedules  │                                                        ↓                                             ↓
 * ┃                     │ NET_RX_SOFTIRQ             │                                                        ↓                                             ↓
 * ┃                     ╰────────────────────────────╯                                                        ↓                                             ↓
 * ┃                                                                                                           ↓                                             ↓
 * ┃                                   ↑ (NET_TX_SOFTIRQ context)                                              ↓                                             ↓
 * ┃                             Context switch                                                                ↓                                             ↓
 * ┃                                   ↓ (NAPI Context)                                                        ↓                                             ↓
 * ┃                                                                                                           ↓                                             ↓
 * ┃                             NET_RX_SOFTIRQ                                                                ↓                                             ↓
 * ┃                                   │                                       ╭───────────────────────────────┴─╮                                           ↓
 * ┃                             ╭─────┴─────╮                                 │ `slsi_txbp_v2_napi_affinity_set`│                                           ↓
 * ┃                             │`napi_poll`│← ← ← ← Change affinity← ← ← ← ← │ CPU affinity control for NAPI   │                                           ↓
 * ┃                             ╰─────┬─────╯                                 ╰─────────────────────────────────╯                                           ↓
 * ┃                                   │                                                                                                                     ↓
 * ┃                  ╭────────────────┴─────────────────╮                                                                                                   ↓
 * ┃                  │`slsi_txbp_v2_maxweight_napi_poll`│                                                                                                   ↓
 * ┃                  ╰────────────────┬─────────────────╯                                                                                                   ↓
 * ┃                                   │                                                                                                                     ↓
 * ┃╭──────────────────────────────────┴───────────────────────────────────────╮  * Weight design:                                                           ↓
 * ┃│                           scheduling_list                                │         ╭────────────┬────────────┬────────────╮                            ↓
 * ┃│ ╭───╮   ╭───────╮  ╭───────╮  ╭───────╮  ╭───────╮  ╭───────╮  ╭───────╮ │      MSB│3B Reserved │1B Delay    │4B Backpres.│LSB                         ↓
 * ┃│ │ H ├───┤STA    ├──┤STA    ├──┤P2P    ├──┤STA    ├──┤P2P    ├──┤STA    │ │         ╰────────────┴────────────┴────────────╯                            ↓
 * ┃│ │ E │   │Qmap 0 │  │Qmap 3 │  │Qmap 2 │  │Qmap 7 │  │Qmap 24│  │Qmap 17│ │     - Backpressure weight (4 bytes):                                        ↓
 * ┃│ │ A │   ├───────┤  ├───────┤  ├───────┤  ├───────┤  ├───────┤  ├───────┤ │       PPS * (queue length - current outstanding data)                       ↓
 * ┃│ │ D │   │W 90   │  │W 50   │  │W 70   │  │W 30   │  │W 40   │  │W 10   │ │     - Delay weight (1 byte): Time since queue submission,                   ↓
 * ┃│ ╰───╯   ╰────┬──╯  ╰───────╯  ╰───────╯  ╰───────╯  ╰───────╯  ╰───────╯ │       normalized by access category-specific deadline.                      ↓
 * ┃╰──────────────┼─────────────────┬─────────────────────────────────────────╯     - Reserved (3 bytes): Currently unused, reserved for future extension   ↓
 * ┃               ↓                 │                                            * TX NAPI chooses the queue with the maximum weight for the service.       ↓
 * ┃               ↓                 │                                                                                                        ╭──────────────┴──────────────────╮
 * ┃               ↓                 │            ╭← ← ← ← ← ← ← ← ← ← ← ← ← ← ← ← ← ← ← ← ← MOD allocation ← ← ← ← ← ← ← ← ← ← ← ← ← ← ← ← ← │ `slsi_txbp_v2_update_mod`       │
 * ┃               ↓                 │            ↓                                                                                           │ Allocate MOD for Netdevice,     │
 * ┃               ↓╭────────────────┴─────────────────╮  * This function performs the core max weight scheduling algorithm:                  │ AC, Session based on active     │
 * ┃               ↓│`slsi_txbp_v2_pop_maxweight_queue`│     1. Scans the list to find the queue with highest weighteue length                │ netdevice and AC                │
 * ┃               ↓│            ╭───────╮             │     2. Removes the highest weight queue from the scheduling list                     ╰─────────────────────────────────╯
 * ┃               └┼→ → → → → → ┤STA    │             │     3. Updates the queue's submission statusess category level
 * ┃                │            │Qmap 0 │             │    A zero weight is assigned to queues in any of these conditions:
 * ┃                │            ╰───┰───╯             │     - When the current outstanding data (COD) exceeds the queue length
 * ┃                ╰────────────────╂─────────────────╯     - When the COD exceeds the MOD at the queue levelheduling process.
 * ┃                                 ┃                       - When the COD exceeds the MOD at the access category level
 * ┃                                 ┃                       - When the COD exceeds the MOD at the network device level
 * ┃                                 ┃                      This prevents over-committing resources at any queueing level. Queues with
 * ┃                                 ┃                      higher weights are given higher priority in the scheduling process.
 * ┃                                 ┃
 * ┃                     ╭───────────┸─────────────╮ * Convert skb to mbulk and transfer data to Firmware
 * ┃                     │`slsi_hip_transmit_frame`│   Refer to hip4 / hip5.c for the implementation details.
 * ┃                     ╰───────────┰─────────────╯
 * ┃                                 ┃
 * ┃                      ╭──────────┸──────────╮ * If NAPI queue is not congested, i.e. netdevice queue >  NAPI queue, and is stopped
 * ┃                      │`netif_wake_subqueue`│   wakeup the corresponding netdevice subqueue to resume service.
 * ┃                      ╰──────────┰──────────╯
 * ┃                                 ┃
 * ┃         ╭─────────╮     ╭───────┸───────╮ * After TX NAPI service, if napi queue is non-empty,
 * ┗━━━━━━━━━┥ RFB IRQ │     │ HOSTIO FH_DAT │   it will be added back to the scheduling list.
 *           ╰────┰────╯     ╰───────┰───────╯   TX NAPI will be repolled if scheduling list is not empty.
 *                ┗━━━Transmission━━━┛
 *
 * 2-1 Design extention for support of multiple HostIO.
 *
 *   Fudamemtial problem keep in mind when there are multiple hostio:
 *   "Queue should be statically bound to one of the hostio buffers" to avoid out of order transmission.
 *   New function `queue_mapping_to_hostio` can be intrpoduced for consistent mapping
 *   from flow to HOSTIO buffer.
 *
 *   Current design: Single scheduling list and HOSTIO buffer.
 *                   Multiple NAPI instances can access the scheduling list and hostio buffer.
 *        ╭────────────────────────────────────────────────────────────────╮
 *        │                         Scheduling list                        │
 *        ╰────────────────────────────────┬───────────────────────────────╯
 *                       ╭─────────────────┴─────────────────╮
 *        ╭──────────────┴─────────────╮      ╭──────────────┴─────────────╮
 *        │ TX NAPI Instance 0         │      │ TX NAPI Instance 1         │
 *        │ NAPI Q A                   │      │ NAPI Q B                   │
 *        ╰──────────────┬─────────────╯      ╰──────────────┬─────────────╯
 *                       ╰─────────────────┬─────────────────╯
 *        ╭────────────────────────────────┴───────────────────────────────╮
 *        │                           HOSTIO Buffer                        │
 *        ╰────────────────────────────────────────────────────────────────╯
 *
 *   Design option 1) Statically divide NAPI Q into disjoint subsets and map each subset to one of the HOSTIO Buffer.
 *        We divide NAPI Q set into disjpoint subsets as many as the number of hostio buffers and
 *        statically map between NAPI Q and its associated HOSTIO Buffer.
 *        ╭────────────────────────────────────────────────────────────────╮
 *        │                         Scheduling list                        │
 *        ╰────────────────────────────────┬───────────────────────────────╯
 *                       ╭─────────────────┴─────────────────╮
 *        ╭──────────────┴─────────────╮      ╭──────────────┴─────────────╮
 *        │ TX NAPI Instance 0         │      │ TX NAPI Instance 1         │
 *        ╰──────────────┬─────────────╯      ╰──────────────┬─────────────╯
 *                       ╰─────────────────┬─────────────────╯
 *                          ╭──────────────┴────────────╮ * Route packets from NAPI Q to the associated HOSTIO buffers.
 *                          │ `queue_mapping_to_hostio` │   Static binding between NAPI Q and HOSTIO buffer is done
 *                          ╰──────────────┬────────────╯   in the last step after napi poll by `queue_mapping_to_hostio`
 *                       ╭─────────────────┴─────────────────╮
 *        ╭──────────────┴─────────────╮      ╭──────────────┴─────────────╮
 *        │ NAPI Q A to HOSTIO 0       │      │ NAPI Q B to HOSTIO 1       │
 *        ╰──────────────┬─────────────╯      ╰──────────────┬─────────────╯
 *        ╭──────────────┴─────────────╮      ╭──────────────┴─────────────╮
 *        │ HOSTIO Buffer 0            │      │ HOSTIO Buffer 1            │
 *        ╰────────────────────────────╯      ╰────────────────────────────╯
 *
 *   Design option 2) Having independent service flow for each HOSTIO Buffers.
 *        By moving `queue_mapping_to_hostio` in earlier stage, we can have
 *        independent service flow.
 *                          ╭───────────────────────────╮ * `queue_mapping_to_hostio` decides designated HOSTIO buffer
 *                          │ `queue_mapping_to_hostio` │   for the given NAPI Q. Indepedent service flow established
 *                          ╰──────────────┬────────────╯   in the early service stage before napi poll.
 *                       ╭─────────────────┴─────────────────╮
 *        ╭──────────────┴─────────────╮      ╭──────────────┴─────────────╮
 *        │ NAPI Q A to HOSTIO 0       │      │ NAPI Q B to HOSTIO 1       │
 *        ╰──────────────┬─────────────╯      ╰──────────────┬─────────────╯
 *        ╭──────────────┴─────────────╮      ╭──────────────┴─────────────╮
 *        │ Scheduling list 0          │      │ Scheduling list 1          │
 *        ╰──────────────┬─────────────╯      ╰──────────────┬─────────────╯
 *        ╭──────────────┴─────────────╮      ╭──────────────┴─────────────╮
 *        │ TX NAPI Instance 0         │      │ TX NAPI Instance 1         │
 *        ╰──────────────┬─────────────╯      ╰──────────────┬─────────────╯
 *        ╭──────────────┴─────────────╮      ╭──────────────┴─────────────╮
 *        │ HOSTIO Buffer 0            │      │ HOSTIO Buffer 1            │
 *        ╰────────────────────────────╯      ╰────────────────────────────╯
 *        We can redefine `select_napi_schedule_list_by_napi_idx` to assign the dedicated scheduling list to each napi as well as
 *        `select_napi_schedule_list_by_queue` to map disjoint queues to each scheduling lists.
 *
 * 3. Flow control (!!!IMPORTANT!!!)
 * 3-1. Netdevice Q <-> NAPI Q
 *      a. Netdevice queue shall be stopped when "netdevice Q len < napi Q len".
 *         It is handled in TX SOFT IRQ context at the end of the packet burst.
 *      b. Netdevice queue shall be wakup when "netdevice Q len > napi Q len".
 *         It is handled in TX NAPI context at the end of the packet burst.
 * 3-2. NAPI Q <-> HOSTIO
 *      a. Netdevice queue shall complete the service if  NAPI Q < COD
 *      b. Netdevice queue shall complete the service if there is no free mbulks.
 *
 * 4. Lock Ordering (!!!IMPORTANT!!!)
 *    slsi_txbp_v2_global::netdev_list_lock
 *    ↓
 *    netdev_vif::tx_netdev_data_lock
 *    ↓
 *    netdev_vif::peer_lock
 *    ↓
 *    slsi_txbp_v2_netdev::arp_lock
 *    ↓
 *    slsi_txbp_v2_napi_scheduling_list::list_lock
 *
 * 5. Logging
 *    It is recommanded to use one of below macro for txbp v2 logging.
 *    Emerg: net_emerg_ratelimited(fmt, ...)
 *    Alert: net_alert_ratelimited(fmt, ...)
 *    Crit: net_crit_ratelimited(fmt, ...)
 *    Err: net_err_ratelimited(fmt, ...)
 *    Noti: net_notice_ratelimited(fmt, ...)
 *    Warn: net_warn_ratelimited(fmt, ...)
 *    Info: net_info_ratelimited(fmt, ...)
 *
 * 6. Completed list
 *    ☑ Initial design and implementation (SCSC-Bug-Id: XXXXXX)
 *
 * 7. To-Do list
 *    ☐ Fix build error (SCSC-Bug-Id: XXXXXX)
 *
 *    ☐ Extend tx_api to support Custom colour handling. (SCSC-Bug-Id: XXXXXX)
 *       We can introudce slsi_txbp_get_colour in tx_api.h and change SLSI_MBULK_COLOUR_SET in mbulk.h as:
 *       #ifndef CONFIG_SCSC_WLAN_TX_API
 *       #define SLSI_MBULK_COLOUR_SET(colour, vif, peer_index, ac_q) (colour = (ac_q << 16) | (peer_index << 8) | (vif))
 *       #else
 *       #include "tx_api.h"
 *       #define SLSI_MBULK_COLOUR_SET(colour, vif_index, skb)    do { \
 *                                                                    colour = slsi_txbp_get_colour(vif_index, skb); \
 *                                                                } while (0)
 *    #endif
 *
 *    ☐ Run basic test (SCSC-Bug-Id: XXXXXX)
 *       - iperf test.
 *
 *    ☐ ndev_vif->peer_lock optimizaiton. (SCSC-Bug-Id: XXXXXX)
 *       ndev_vif->peer_lock can be replaced with rwlock_t to allow concurrency.
 *
 *    ☐ Run WMM WFA test program including wifi 7 (SCSC-Bug-Id: XXXXXX)
 *
 *    ☐ Run test with hip4 (SCSC-Bug-Id: XXXXXX)
 *       `slsi_hip_setup_post` is not called in hip4.
 *
 *    ☐ Use threaded napi for Tx done. (SCSC-Bug-Id: XXXXXX)
 *       Use threaded napi for tx done. (tasklet will be deprecated soon. REF: https://lkml.org/lkml/2024/4/3/1295)
 *       Repoll napi with irq disabled if RFB queue is not empty.
 *
 *    ☐ Port slsi_tx_get_cod for procfs (SCSC-Bug-Id: XXXXXX)
 *
 *    ☐ Implement hysteresis for napi LOW HIGH / cpu LOW LOW-MID MID MID-HIGH HIGH state transition. (SCSC-Bug-Id: XXXXXX)
 *
 *    ☐ Investigate tput with respect to the number of napi instances. (SCSC-Bug-Id: XXXXXX)
 *
 *    ☐ Kunit test (SCSC-Bug-Id: XXXXXX)
 */

/**
 * Queue configuration for different traffic classes
 *
 * The WiFi driver implements a multi-queue system to handle different
 * traffic classes with appropriate QoS priorities.
 */
#define SLSI_TXBP_V2_NUM_OF_AC			(4)	  /* Number of access categories (BE, BK, VI, VO) */
#define SLSI_TXBP_V2_XPS_SESSION		(8)	  /* XPS sessions per AC for CPU distribution */
#define SLSI_TXBP_V2_NUM_OF_DATA_QUEUE		(SLSI_TXBP_V2_NUM_OF_AC * SLSI_TXBP_V2_XPS_SESSION)
#define SLSI_TXBP_V2_NUM_OF_CTRL_QUEUE		(2)	  /* Control queues (priority and ARP) */
#define SLSI_TXBP_V2_NUM_OF_QUEUE		(SLSI_TXBP_V2_NUM_OF_DATA_QUEUE + SLSI_TXBP_V2_NUM_OF_CTRL_QUEUE)

/**
* Queue index definitions for access categories
*
* Each access category has multiple queues to support XPS (Transmit Packet
* Steering), which allows for better CPU utilization by distributing packet
* processing across multiple cores.
*/
#define SLSI_TXBP_V2_QUEUE_MAPPING_BE		(0)	  /* Best Effort traffic */
#define SLSI_TXBP_V2_QUEUE_MAPPING_BK		(SLSI_TXBP_V2_QUEUE_MAPPING_BE + SLSI_TXBP_V2_XPS_SESSION)  /* Background traffic */
#define SLSI_TXBP_V2_QUEUE_MAPPING_VI		(SLSI_TXBP_V2_QUEUE_MAPPING_BK + SLSI_TXBP_V2_XPS_SESSION)  /* Video traffic */
#define SLSI_TXBP_V2_QUEUE_MAPPING_VO		(SLSI_TXBP_V2_QUEUE_MAPPING_VI + SLSI_TXBP_V2_XPS_SESSION)  /* Voice traffic */
#define SLSI_TXBP_V2_QUEUE_MAPPING_PRIORITY	(SLSI_TXBP_V2_QUEUE_MAPPING_VO + SLSI_TXBP_V2_XPS_SESSION)  /* Priority control */
#define SLSI_TXBP_V2_QUEUE_MAPPING_ARP		(SLSI_TXBP_V2_QUEUE_MAPPING_PRIORITY + 1)  /* ARP packets */

#define SLSI_TXBP_V2_BYTES_TO_MBITS(bytes)		((bytes * 8) / (1000 * 1000))
#define SLSI_TXBP_V2_MBPS_TO_BYTES_PER_SEC(mbps)	((mbps * 1000 * 1000) / 8)

/**
 * Queue Mapping Macros
 *
 * These macros handle the mapping between Access Categories (AC),
 * transmission sessions, and queue IDs in the TXBP V2.
 *
 * SLSI_TXBP_V2_AC_SESSION_TO_QUEUE_MAPPING:
 *   Calculates a unique queue ID from an AC value and session number.
 *   queue_id = (ac * SLSI_TXBP_V2_XPS_SESSION) + session
 *
 * SLSI_TXBP_V2_QUEUE_MAPPING_TO_AC:
 *   Extracts the Access Category (AC) from a queue ID.
 *   ac = queue_id / SLSI_TXBP_V2_XPS_SESSION
 *
 * SLSI_TXBP_V2_QUEUE_MAPPING_TO_SESSION:
 *   Extracts the session number from a queue ID.
 *   session = queue_id % SLSI_TXBP_V2_XPS_SESSION
 *
 * These macros enable the driver to efficiently map between logical traffic
 * categories and physical transmission queues while maintaining QoS priorities.
 */
#define SLSI_TXBP_V2_AC_SESSION_TO_QUEUE_MAPPING(ac, session) \
							(ac * SLSI_TXBP_V2_XPS_SESSION + session)
#define SLSI_TXBP_V2_QUEUE_MAPPING_TO_AC(qmap) \
							(qmap / SLSI_TXBP_V2_XPS_SESSION)
#define SLSI_TXBP_V2_QUEUE_MAPPING_TO_SESSION(qmap) \
							(qmap % SLSI_TXBP_V2_XPS_SESSION)

/**
* NAPI and scheduling configuration
*
* NAPI (New API) reduces interrupt overhead by polling for new packets
* during high traffic periods.
*/
#define SLSI_TXBP_V2_NUM_OF_NAPI_INSTANCES	(2)	  /* NAPI instances for polling */

/**
* SLSI_TXBP_V2_AC_ACTIVE_MS - Activity timeout for access categories
*
* An access category is considered active for this duration after one of its
* queues is scheduled. This helps with resource allocation decision.
*/
#define SLSI_TXBP_V2_AC_ACTIVE_MS		(200)

/**
* SLSI_TXBP_V2_NETDEV_ACTIVE_MBPS - Throughput threshold for active devices
*
* A network device is marked active when its throughput exceeds this value.
* Active devices may receive different treatment for resource allocation,
* scheduling priorities.
*/
#define SLSI_TXBP_V2_NETDEV_ACTIVE_MBPS		(10)

/**
* SLSI_TXBP_V2_MOD_UNLIMITED - Maximum Outstanding Data limit set to unlimited
*
* This constant defines the maximum value for MOD (Maximum Outstanding Data) counters
* when no practical limit should be enforced. It's used to effectively disable flow control
* at queue, access category, or network device levels.
*
* The value 0x7FFFFFFF is chosen as the maximum positive 32-bit signed integer,
* ensuring it's large enough to never be reached in practice while remaining
* compatible with atomic counter operations.
*/
#define SLSI_TXBP_V2_MOD_UNLIMITED		(0x7FFFFFFF)

/**
 * SLSI_TXBP_V2_COLOUR_MAGIC - Magic identifier value for mbulk
 *
 * This constant defines the standard magic value (0x01) used in the 'magic' field
 * of the slsi_txbp_v2_colour.decomposed_colour structure. The magic field serves
 * as an identifier or validation marker for properly formatted color values in
 * the TXBP v2 implementation.
 *
 * This value occupies the highest byte (byte 3) of the 32-bit colour field when
 * used in the decomposed color structure.
 */
#define SLSI_TXBP_V2_COLOUR_MAGIC		(0x01)

/**
 * SLSI_TXBP_V2_WAKEUP_MARGIN - Hysteresis margin for wake condition
 *
 * This constant defines the margin used in the queue wake-up decision to prevent
 * excessive stop/wake thrashing. The netdevice subqueue is restarted only when
 * the g.cod plus this margin is less than g.mod minus mbulk guard.
 *
 * A non-zero margin creates hysteresis in the flow control mechanism:
 * - Queue is stopped when: global.cod >= global.mod - guard
 * - Queue is wakened when: global.cod + MARGIN <= global.mod - guard
 *
 * This approach prevents rapid oscillation between stopped and active states
 * when both queues have similar lengths, improving stability and performance.
 *
 * Default: 5 packets
 */
#define SLSI_TXBP_V2_WAKEUP_MARGIN		(5)

/**
 * SLSI_TXBP_V2_MBULK_GUARD - margin for prevent mbulk pool from empty.
 *
 * This constant defines the guard used in napi_poll function to prevent
 * mbulk pool is getting empty. Without this guard, host fail to add BD
 * in high performance mode and 0x2a05 FW panic can happen. 
 *
 * This value can be optimize form the experiment. Current default value 10
 * is transplat from txbp version 1 (SLSI_TX_BP_MBULK_GUARD)
 *
 * Default: 10 packets
 */
#define SLSI_TXBP_V2_MBULK_GUARD		(10)

/* Forward declarations for transmit backpressure structures */
enum slsi_txbp_v2_active_ac;
enum slsi_txbp_v2_active_netdev;
struct slsi_txbp_v2_colour;
struct slsi_txbp_v2_max_weight;
struct slsi_txbp_v2_napi;
struct slsi_txbp_v2_statistics;
enum slsi_txbp_v2_queue_state_mask;
struct slsi_txbp_v2_napi_queue;
struct slsi_txbp_v2_access_category;
struct slsi_txbp_v2_netdev;
struct slsi_txbp_v2_napi_scheduling_list;
enum slsi_txbp_v2_napi_mode;
enum slsi_txbp_v2_qos;
struct slsi_txbp_v2_cpu_freq_policy;
struct slsi_txbp_v2_global;

/**
 * enum slsi_txbp_v2_active_ac - Bitmap enumeration for active access categories
 * @SLSI_TXBP_V2_AC_NONE: No active access categories (0000)
 * @SLSI_TXBP_V2_AC_BE: Best Effort active (0001)
 * @SLSI_TXBP_V2_AC_BK: Background active (0010)
 * @SLSI_TXBP_V2_AC_BE_BK: Best Effort and Background active (0011)
 * @SLSI_TXBP_V2_AC_VI: Video active (0100)
 * @SLSI_TXBP_V2_AC_BE_VI: Best Effort and Video active (0101)
 * @SLSI_TXBP_V2_AC_BK_VI: Background and Video active (0110)
 * @SLSI_TXBP_V2_AC_BE_BK_VI: Best Effort, Background, and Video active (0111)
 * @SLSI_TXBP_V2_AC_VO: Voice active (1000)
 * @SLSI_TXBP_V2_AC_BE_VO: Best Effort and Voice active (1001)
 * @SLSI_TXBP_V2_AC_BK_VO: Background and Voice active (1010)
 * @SLSI_TXBP_V2_AC_BE_BK_VO: Best Effort, Background, and Voice active (1011)
 * @SLSI_TXBP_V2_AC_VI_VO: Video and Voice active (1100)
 * @SLSI_TXBP_V2_AC_BE_VI_VO: Best Effort, Video, and Voice active (1101)
 * @SLSI_TXBP_V2_AC_BK_VI_VO: Background, Video, and Voice active (1110)
 * @SLSI_TXBP_V2_AC_ALL: All access categories active (1111)
 *
 * This enumeration represents all possible combinations of active access categories
 * in a 4-bit bitmap. Each bit represents a specific 802.11e access category:
 * Bit 0 (LSB): BE (Best Effort)
 * Bit 1: BK (Background)
 * Bit 2: VI (Video)
 * Bit 3 (MSB): VO (Voice)
 * 
 * An access category is considered active if any queue belonging to that
 * category has been scheduled within SLSI_TXBP_V2_AC_ACTIVE_MS milliseconds.
 */
 enum slsi_txbp_v2_active_ac {
	SLSI_TXBP_V2_AC_NONE,
	SLSI_TXBP_V2_AC_BE,
	SLSI_TXBP_V2_AC_BK,
	SLSI_TXBP_V2_AC_BE_BK,
	SLSI_TXBP_V2_AC_VI,
	SLSI_TXBP_V2_AC_BE_VI,
	SLSI_TXBP_V2_AC_BK_VI,
	SLSI_TXBP_V2_AC_BE_BK_VI,
	SLSI_TXBP_V2_AC_VO,
	SLSI_TXBP_V2_AC_BE_VO,
	SLSI_TXBP_V2_AC_BK_VO,
	SLSI_TXBP_V2_AC_BE_BK_VO,
	SLSI_TXBP_V2_AC_VI_VO,
	SLSI_TXBP_V2_AC_BE_VI_VO,
	SLSI_TXBP_V2_AC_BK_VI_VO,
	SLSI_TXBP_V2_AC_ALL,
};

/**
 * enum slsi_txbp_v2_active_netdev - Bitmap enumeration for active network device types
 * @SLSI_TXBP_V2_NETDEV_NONE: No active network devices (0000)
 * @SLSI_TXBP_V2_NETDEV_STA: Station device active (0001)
 * @SLSI_TXBP_V2_NETDEV_P2P: P2P device active (0010)
 * @SLSI_TXBP_V2_NETDEV_STA_P2P: Station and P2P devices active (0011)
 * @SLSI_TXBP_V2_NETDEV_MHS: Mobile Hotspot device active (0100)
 * @SLSI_TXBP_V2_NETDEV_STA_MHS: Station and Mobile Hotspot devices active (0101)
 * @SLSI_TXBP_V2_NETDEV_P2P_MHS: P2P and Mobile Hotspot devices active (0110)
 * @SLSI_TXBP_V2_NETDEV_STA_P2P_MHS: Station, P2P, and Mobile Hotspot devices active (0111)
 * @SLSI_TXBP_V2_NETDEV_NAN: NAN device active (1000)
 * @SLSI_TXBP_V2_NETDEV_STA_NAN: Station and NAN devices active (1001)
 * @SLSI_TXBP_V2_NETDEV_P2P_NAN: P2P and NAN devices active (1010)
 * @SLSI_TXBP_V2_NETDEV_STA_P2P_NAN: Station, P2P, and NAN devices active (1011)
 * @SLSI_TXBP_V2_NETDEV_MHS_NAN: Mobile Hotspot and NAN devices active (1100)
 * @SLSI_TXBP_V2_NETDEV_STA_MHS_NAN: Station, Mobile Hotspot, and NAN devices active (1101)
 * @SLSI_TXBP_V2_NETDEV_P2P_MHS_NAN: P2P, Mobile Hotspot, and NAN devices active (1110)
 * @SLSI_TXBP_V2_NETDEV_ALL: All network device types active (1111)
 *
 * This enumeration represents all possible combinations of active network devices
 * in a 4-bit bitmap. Each bit represents a specific network device type:
 * Bit 0 (LSB): STA (Station)
 * Bit 1: P2P (Peer-to-Peer)
 * Bit 2: MHS (Mobile Hotspot)
 * Bit 3 (MSB): NAN (Neighbor Awareness Networking)
 *
 * A network device type is considered active if any queue belonging to that
 * network device type has been scheduled within SLSI_TXBP_V2_NETDEV_ACTIVE_MS milliseconds.
 */
 enum slsi_txbp_v2_active_netdev {
	SLSI_TXBP_V2_NETDEV_NONE,
	SLSI_TXBP_V2_NETDEV_STA,
	SLSI_TXBP_V2_NETDEV_P2P,
	SLSI_TXBP_V2_NETDEV_STA_P2P,
	SLSI_TXBP_V2_NETDEV_MHS,
	SLSI_TXBP_V2_NETDEV_STA_MHS,
	SLSI_TXBP_V2_NETDEV_P2P_MHS,
	SLSI_TXBP_V2_NETDEV_STA_P2P_MHS,
	SLSI_TXBP_V2_NETDEV_NAN,
	SLSI_TXBP_V2_NETDEV_STA_NAN,
	SLSI_TXBP_V2_NETDEV_P2P_NAN,
	SLSI_TXBP_V2_NETDEV_STA_P2P_NAN,
	SLSI_TXBP_V2_NETDEV_MHS_NAN,
	SLSI_TXBP_V2_NETDEV_STA_MHS_NAN,
	SLSI_TXBP_V2_NETDEV_P2P_MHS_NAN,
	SLSI_TXBP_V2_NETDEV_ALL,
};

/**
 * struct slsi_txbp_v2_colour - Structure representing color information for mbulk
 *
 * This structure contains color information using a union to provide access either as a
 * consolidated 32-bit unsigned integer or as individual decomposed components.
 *
 * The decomposed_colour struct provides access to individual components with the following
 * memory layout:
 *    ╭──────────┬──────────────────┬──────────────╮
 * MSB│ 1B Magic │ 1B queue_mapping │ 2B vif_index │LSB
 *    ╰──────────┴──────────────────┴──────────────╯
 * All components are packed to ensure the entire structure occupies exactly 4 bytes
 * with no padding between fields.
 */
struct slsi_txbp_v2_colour {
	union {
		unsigned int colour;			  /* 32-bit consolidated color value */
		struct {
			unsigned short vif_index;	 /* vif index (bytes 0-1) */
			unsigned char queue_mapping;  /* queue mapping (byte 2) */
			unsigned char magic;		  /* magic `SLSI_TXBP_V2_COLOUR_MAGIC` */
		} __packed decomposed_colour;
	} __packed u;
} __packed;

/**
 * struct slsi_txbp_v2_max_weight - Maximum weight structure with dual access methods
 *
 * This structure provides two ways to access weight information:
 * 1. As a single unified 'weight' value for simple operations
 * 2. As decomposed components for fine-grained control
 *
 * Memory layout (64-bit):
 * ╭─────────────────────┬────────┬──────────╮
 * │   2B Reserved       │ 2B DW  │   4B BPW │
 * ╰─────────────────────┴────────┴──────────╯
 * High priority           Low priority fields
 * where:
 *   - BPW (backpressure_w): 4-byte value controlling backpressure weight
 *   - DW (delay_w): 2-byte value controlling delay weight
 *   - Reserved: 2 bytes reserved for future extensions
 *
 * The structure uses packed attributes to ensure memory efficiency and
 * proper byte alignment for both access methods.
 */
 struct slsi_txbp_v2_max_weight {
	union {
		unsigned long weight;
		struct {
			unsigned int backpressure_w;  /* Backpressure weight component */
			uint16_t delay_w;		/* Delay weight component */
			unsigned char rsv[2];		 /* Reserved bytes for future use */
		} __packed decomposed_weight;
	} __packed u;
} __packed;

/**
 * struct slsi_txbp_v2_napi - NAPI context for max weight scheduling
 * @instance: Standard NAPI structure for network processing
 * @napi_idx: Index identifier for this NAPI instance
 * @preferred_cpu_affinity_map: Bitmask of CPUs this NAPI should prefer to run on
 * @napi_scheduling_list: Pointer to the scheduling list this NAPI services
 *
 * This structure represents a NAPI instance that implements the max weight
 * scheduling algorithm for packet transmission.
 */
struct slsi_txbp_v2_napi {
	struct napi_struct instance;
	int napi_idx;
	unsigned int preferred_cpu_affinity_map;
	struct slsi_txbp_v2_napi_scheduling_list *napi_scheduling_list;
};

/**
 * struct slsi_txbp_v2_statistics - Common statistics for TX backpressure tracking
 * @pps: Packets per second rate
 * @mbps: Megabits per second rate
 * @cod: Current Outstanding Data counter (atomic)
 * @mod: Maximum Outstanding Data limit (atomic)
 * @submit_time: Timestamp of last submission
 *
 * This structure centralizes common metrics used throughout the TX
 * backpressure system for consistent tracking at different levels:
 * queue, access category, network device, and global.
 */
 struct slsi_txbp_v2_statistics {
	unsigned int pps;
	unsigned int mbps;
	atomic_t cod;
	atomic_t mod;
	unsigned long submit_time;
};

/**
 * enum slsi_txbp_v2_queue_state_mask - Bit masks for queue state tracking
 * @SLSI_TXBP_V2_Q_MASK_SUBMITTED: Indicates the queue has been submitted for processing
 * @SLSI_TXBP_V2_Q_MASK_BEING_SERVED: Indicates the queue is currently being serviced
 * @SLSI_TXBP_V2_Q_MASK_DEACTIVATED: Indicates the queue has been deactivated and should not be scheduled
 *
 * These bit masks are used to track various states of transmission queues
 * in the TXBP V2 implementation. Multiple states can be active simultaneously
 * by setting different bits in the q_state field of slsi_txbp_v2_napi_queue.
 * State bits are manipulated using the set/clear/test functions.
 */
enum slsi_txbp_v2_queue_state_mask {
	SLSI_TXBP_V2_Q_MASK_SUBMITTED = BIT(0),
	SLSI_TXBP_V2_Q_MASK_BEING_SERVED = BIT(1),
	SLSI_TXBP_V2_Q_MASK_DEACTIVATED = BIT(2)
};

/**
 * struct slsi_txbp_v2_napi_queue - Queue structure for packet transmission
 * @list: List entry for inclusion in scheduling list
 * @q: Actual queue of packets waiting to be transmitted
 * @queue_mapping: Maps to associated netdevice queue index
 * @packets_sent: Counter of packets sent through this queue
 * @bytes_sent: Counter of bytes sent through this queue
 * @stats: Statistics tracking for this queue
 * @q_state: State bitmap for queue status tracking:
 *           - SLSI_TXBP_V2_Q_MASK_SUBMITTED (BIT(0)): Queue is submitted for service
 *           - SLSI_TXBP_V2_Q_MASK_BEING_SERVED (BIT(1)): Queue is currently being processed
 *           - SLSI_TXBP_V2_Q_MASK_DEACTIVATED (BIT(2)): Queue is deactivated
 * @access_category: Pointer to associated access category for QoS mapping
 * @netdev: Pointer to associated network device context
 *
 * This structure represents a transmission queue with associated metrics
 * used by the max weight scheduling algorithm to determine service order.
 * The queue_mapping field provides a mapping to the corresponding netdevice
 * queue, allowing direct association between driver queues and kernel
 * networking stack queues.
 */
 struct slsi_txbp_v2_napi_queue {
	struct list_head list;
	struct sk_buff_head q;
	int queue_mapping;
	unsigned int packets_sent;
	unsigned int bytes_sent;
	struct slsi_txbp_v2_statistics stats;
	unsigned char q_state;
	struct slsi_txbp_v2_access_category *access_category;
	struct slsi_txbp_v2_netdev *netdev;
};

/**
 * struct slsi_txbp_v2_access_category - Access category data structure for QoS
 * @stats: Statistics tracking for this access category
 * @netdev: Pointer back to the parent network device context
 * 
 * This structure maintains per-access-category metrics and statistics
 * for Quality of Service (QoS) implementation. It accumulates statistics
 * from all queues belonging to the same access category.
 */
 struct slsi_txbp_v2_access_category {
	struct slsi_txbp_v2_statistics stats;
	struct slsi_txbp_v2_netdev *netdev;
};

/**
 * struct slsi_txbp_v2_netdev - Per-netdev context for transmit backpressure
 * @list: List entry for inclusion in global netdev list
 * @napi_queue: Array of data queues for this network device
 * @access_category: Array of access categories for QoS traffic handling
 * @active_ac: Bit-field indicating scheduled access categories:
 *             LSB corresponds to BE (Best Effort) and MSB corresponds to VO (Voice).
 *             A bit is set to 1 if any queue belonging to that specific AC is
 *             scheduled within SLSI_TXBP_V2_AC_ACTIVE_MS milliseconds.
 * @arp_lock: Spinlock protecting ARP flow control
 * @stats: Statistics tracking for this network device
 * @dev: Pointer to associated network device
 *
 * This structure manages the queues for a specific network interface,
 * organizing them by traffic class for the max weight scheduler.
 */
 struct slsi_txbp_v2_netdev {
	struct list_head list;
	struct slsi_txbp_v2_napi_queue napi_queue[SLSI_TXBP_V2_NUM_OF_DATA_QUEUE];
	struct slsi_txbp_v2_access_category access_category[SLSI_TXBP_V2_NUM_OF_AC];
	enum slsi_txbp_v2_active_ac active_ac;
	spinlock_t arp_lock;
	struct slsi_txbp_v2_statistics stats;
	struct net_device *dev;
};


/**
 * struct slsi_txbp_v2_napi_scheduling_list - Scheduling list for max weight algorithm
 * @list: List of queues
 * @list_lock: Spinlock protecting the scheduling list
 *
 * This structure maintains a list of queues to be serviced by
 * the max weight scheduler.
 */
struct slsi_txbp_v2_napi_scheduling_list {
	struct list_head list;
	spinlock_t list_lock;
};

/**
 * enum slsi_txbp_v2_napi_mode - Defines NAPI processing modes based on traffic conditions
 * @SLSI_TXBP_V2_NAPI_MODE_INIT: Initial mode before traffic assessment
 * @SLSI_TXBP_V2_NAPI_MODE_LOW: Low-performance mode used during light traffic conditions
 *                              to optimize power consumption
 * @SLSI_TXBP_V2_NAPI_MODE_HIGH: High-performance mode activated during heavy traffic conditions
 *                               to maximize throughput and minimize latency
 *
 * This enumeration defines NAPI node used by the transmit backpressure
 * system to adjust CPU affinity based on current network traffic levels.
 */
enum slsi_txbp_v2_napi_mode {
	SLSI_TXBP_V2_NAPI_MODE_INIT,
	SLSI_TXBP_V2_NAPI_MODE_LOW,
	SLSI_TXBP_V2_NAPI_MODE_HIGH
 };
 
/**
 * SLSI_TXBP_V2_NAPI_MODE_TO_STR - Convert NAPI mode enum to string representation
 * @mode: The NAPI mode enum value to convert
 *
 * This macro converts a slsi_txbp_v2_napi_mode enum value to its corresponding
 * string representation for debugging and logging purposes.
 *
 * Return: A const char pointer to the string representation of the mode
 */
#define SLSI_TXBP_V2_NAPI_MODE_TO_STR(mode) \
						((mode) == SLSI_TXBP_V2_NAPI_MODE_INIT ? "INIT" : \
						 (mode) == SLSI_TXBP_V2_NAPI_MODE_LOW ? "LOW" : \
						 (mode) == SLSI_TXBP_V2_NAPI_MODE_HIGH ? "HIGH" : "UNKNOWN")

/**
 * enum slsi_txbp_v2_qos - QoS (Quality of Service) states for TX backpressure
 * @SLSI_TXBP_V2_QOS_INIT: Initial QoS state during system startup
 * @SLSI_TXBP_V2_QOS_LOW: Low throughput QoS mode, typically <250 Mbps
 * @SLSI_TXBP_V2_QOS_LOW_MID: Low-Mid throughput QoS mode, typically 250-500 Mbps
 * @SLSI_TXBP_V2_QOS_MID: Mid throughput QoS mode, typically 500-750 Mbps
 * @SLSI_TXBP_V2_QOS_MID_HIGH: Mid-High throughput QoS mode, typically 750-1000 Mbps
 * @SLSI_TXBP_V2_QOS_HIGH: High throughput QoS mode, typically >1000 Mbps
 *
 * This enumeration defines the QoS states used by the transmit backpressure
 * system to adjust CPU frequency.
 *
 * The throughput thresholds for state transitions are configurable via:
 *   - txbp_v2_low_mid_perf_qos_threshold_mbps: Low-mid mode transition (default: 250 Mbps)
 *   - txbp_v2_mid_perf_qos_threshold_mbps: Mid mode transition (default: 500 Mbps)
 *   - txbp_v2_mid_high_perf_qos_threshold_mbps: Mid-high mode transition (default: 750 Mbps)
 *   - txbp_v2_high_perf_qos_threshold_mbps: High mode transition (default: 1000 Mbps)
 */
 enum slsi_txbp_v2_qos {
	SLSI_TXBP_V2_QOS_INIT,
	SLSI_TXBP_V2_QOS_LOW,
	SLSI_TXBP_V2_QOS_LOW_MID,
	SLSI_TXBP_V2_QOS_MID,
	SLSI_TXBP_V2_QOS_MID_HIGH,
	SLSI_TXBP_V2_QOS_HIGH
};

/**
 * SLSI_TXBP_V2_QOS_TO_STR - Convert QoS mode to string representation
 * @qos: QoS enumeration value to convert
 *
 * This macro provides a human-readable string representation of the
 * QoS mode for logging and debugging purposes.
 *
 * Return: Constant string pointer representing the QoS mode
 */
#define SLSI_TXBP_V2_QOS_TO_STR(qos) \
	((qos) == SLSI_TXBP_V2_QOS_INIT ? "INIT" : \
	 (qos) == SLSI_TXBP_V2_QOS_LOW ? "LOW" : \
	 (qos) == SLSI_TXBP_V2_QOS_LOW_MID ? "LOW_MID" : \
	 (qos) == SLSI_TXBP_V2_QOS_MID ? "MID" : \
	 (qos) == SLSI_TXBP_V2_QOS_MID_HIGH ? "MID_HIGH" : \
	 (qos) == SLSI_TXBP_V2_QOS_HIGH ? "HIGH" : "UNKNOWN")

/**
 * struct slsi_txbp_v2_cpu_freq_policy - CPU frequency policy tracking structure
 * @list: List entry for inclusion in the global policy list
 * @policy: Pointer to the cpufreq policy for a CPU cluster
 * @qos_req: Frequency QoS request for setting minimum frequency
 *
 * This structure tracks CPU frequency policies and QoS requests for each
 * CPU cluster in the system. It's used by the TX backpressure system to
 * dynamically adjust minimum CPU frequencies based on network throughput
 * to balance performance and power consumption.
 */
 struct slsi_txbp_v2_cpu_freq_policy {
	struct list_head list;
	struct cpufreq_policy* policy;
	struct freq_qos_request qos_req;
};

/**
 * struct slsi_txbp_v2_global - Global context for transmit backpressure v2
 * @netdev_list: List of registered network devices using this system
 * @netdev_list_lock: RW lock protecting the netdev list
 * @sdev: Pointer to associated SLSI device context
 * @stats: Global statistics tracking
 * @active_netdev: Bitmap tracking active network device types
 * @tx_napi_thread_netdev: Dummy netdev for threaded NAPI instance
 * @napi_scheduling_list: Scheduling list for max weight algorithm
 * @napi: Array of NAPI instances for max weight service
 * @napi_mode: Current NAPI processing mode (LOW/HIGH)
 * @cpu_freq_policy_list: List of CPU frequency policies for dynamic CPU scaling
 * @qos: Current QoS level of the system (LOW/MID/HIGH)
 * @conf_manager_activated: Flag indicating if config manager is active
 * @conf_manager: Delayed work for configuration management
 *
 * This structure is the top-level context for the transmit backpressure v2
 * system, managing multiple network devices, NAPI instances, and the
 * max weight scheduling algorithm. The system dynamically adjusts to
 * network conditions, prioritizing traffic based on QoS requirements
 * and current load. It also handles CPU frequency scaling based on
 * throughput conditions to optimize power consumption and performance.
 */
 struct slsi_txbp_v2_global {
	struct list_head netdev_list;
	rwlock_t netdev_list_lock;
	struct slsi_dev *sdev;
	struct slsi_txbp_v2_statistics stats;
	enum slsi_txbp_v2_active_netdev active_netdev;

	struct net_device tx_napi_thread_netdev;
	struct slsi_txbp_v2_napi_scheduling_list napi_scheduling_list;
	struct slsi_txbp_v2_napi napi[SLSI_TXBP_V2_NUM_OF_NAPI_INSTANCES];
	enum slsi_txbp_v2_napi_mode napi_mode;

	struct list_head cpu_freq_policy_list;
	enum slsi_txbp_v2_qos qos;

	bool conf_manager_activated;
	struct delayed_work conf_manager;
};

#define AC_CATEGORIES (4)
#define SLSI_TX_DATA_QUEUE_NUM       (AC_CATEGORIES)
#define SLSI_TX_CTRL_QUEUE_NUM       (2)
#define SLSI_TX_TOTAL_QUEUES         (SLSI_TX_DATA_QUEUE_NUM + SLSI_TX_CTRL_QUEUE_NUM)
#define SLSI_TX_PRIORITY_Q_INDEX     (SLSI_TX_DATA_QUEUE_NUM)
#define SLSI_TX_ARP_Q_INDEX          (SLSI_TX_PRIORITY_Q_INDEX + 1)
#define SLSI_TX_BP_MBULK_GUARD       (10)
#define SLSI_TX_LBM_RUNNING          (0x2)
#define SLSI_TX_NAPI_ENABLED         (0x1)
#define SLSI_TX_NAPI_POLLING         (SLSI_TX_NAPI_ENABLED << 1)

struct txq_stats {
	ktime_t stop;
	ktime_t wake;
	ktime_t cumulated_stop;
	ktime_t cumulated_wake;
	ktime_t last_cumulated_stop;
	ktime_t last_cumulated_wake;
};

struct txbp_data {
	rwlock_t cod_lock;
	int cod;
	struct list_head vif_list;
	rwlock_t vif_lock;
	u32 vif_cnt;
	u32 bp_mod;
	u32 peers;
#ifdef CONFIG_SCSC_WLAN_ADAPTIVE_TX_MOD
	 atomic_t backlog;
#endif
};

#define MX_CLAIM_STATE_DEFERRED (0x1)
#define MX_CLAIM_STATE_CLAIMED (0x2)
struct tx_struct {
#ifdef CONFIG_SCSC_WLAN_LOAD_BALANCE_MANAGER
	unsigned long lbm_bh_state;
#else
	struct napi_struct napi;
	u8 target_cpu;
	call_single_data_t csd;
#endif
	unsigned long napi_state;
	struct sk_buff_head *assigned_q[SLSI_TX_DATA_QUEUE_NUM];
	struct slsi_dev *sdev;
	struct net_device *ndev;
};

struct tx_netdev_data {
	struct list_head list;
	int netdev_mod;
	int netdev_cod;
	int ac_cod[AC_CATEGORIES];
	int ac_completed[AC_CATEGORIES];
	struct net_device napi_netdev;
	u8 ac_presence;
	u8 ac_presence_update;
	unsigned long last_presence_check_time;
	struct sk_buff_head q[SLSI_TX_DATA_QUEUE_NUM];
	struct txq_stats qstat[SLSI_TX_DATA_QUEUE_NUM];
	struct tx_struct tx;
	/* tx arp lock for vif */
	spinlock_t arp_lock;
#ifdef CONFIG_SCSC_WLAN_LOAD_BALANCE_MANAGER
	struct bh_struct *bh_tx;
	unsigned int dedicated_napi;
#endif
#ifdef CONFIG_SCSC_WLAN_ADAPTIVE_TX_MOD
	atomic_t backlog;
#endif
};

#ifdef SCSC_WLAN_PRE_AGGREGATE_AMSDU
struct subframe_list {
	struct list_head list;
	int len;
	int count;
	struct sk_buff *first;
	struct timer_list timer;
	struct net_device *dev;
	struct work_struct timeout_work;
	/* subframe_list lock */
	spinlock_t list_lock;
};
#endif

/**
 * For procfs txbp_cod.
 */
int slsi_tx_get_cod(struct slsi_dev *sdev, void *tx_priv, int *gcod, int *netdev_cod, int *ac_cod);
#endif
