partdown 3
assembly "nfpga Nose case" {
  param panel_fit = 0.25 mm in 0.1..0.5 mm "Gap round each port panel"

  use base = part("nose_base.part")
  use body = part("nose_body.part")
  use flap = part("nose_flap.part")
  use power = part("nose_power.part")
  use reset = part("nose_reset.part")
  use front_panel = part("front_panel.part", fit: panel_fit)
  use rear_left = part("rear_panel_left.part", fit: panel_fit)
  use rear_right = part("rear_panel_right.part", fit: panel_fit)
  use deck = part("deck.part")
  use boards = part("boards.part")
  use reader = part("reader.part")
  use parts = part("connectors.part")
  use switches = part("switches.part")
  use ports = part("ports.part")
  use av = part("av_jacks.part")
  use rear_boards = part("rear_boards.part")

  joint body_on = fixed(base.origin_frame, body.origin_frame, same_way: true)
  // The NES cart pushes the flap in
  joint flap_on = revolute(base.flap_hinge, flap.flap_hinge, same_way: true, limit: 0..90 deg, at: 0 deg)
  // The keys and their switch board come away with the body
  joint power_on = fixed(body.origin_frame, power.origin_frame, same_way: true)
  joint reset_on = fixed(body.origin_frame, reset.origin_frame, same_way: true)
  joint switches_on = fixed(body.origin_frame, switches.origin_frame, same_way: true)
  // Each port panel carries its own sockets, so it lifts out whole for a reprint
  joint front_panel_on = fixed(base.origin_frame, front_panel.origin_frame, same_way: true)
  joint ports_on = fixed(front_panel.origin_frame, ports.origin_frame, same_way: true)
  joint rear_left_on = fixed(base.origin_frame, rear_left.origin_frame, same_way: true)
  joint av_on = fixed(rear_left.origin_frame, av.origin_frame, same_way: true)
  joint rear_right_on = fixed(base.origin_frame, rear_right.origin_frame, same_way: true)
  joint rear_boards_on = fixed(rear_right.origin_frame, rear_boards.origin_frame, same_way: true)
  joint deck_on = fixed(base.origin_frame, deck.origin_frame, same_way: true)
  joint boards_on = fixed(base.origin_frame, boards.origin_frame, same_way: true)
  joint reader_on = fixed(deck.origin_frame, reader.origin_frame, same_way: true)
  joint parts_on = fixed(base.origin_frame, parts.origin_frame, same_way: true)
}
