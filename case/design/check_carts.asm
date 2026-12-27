partdown 3
assembly "Check: both carts in" {
  // The case with an NES cart pushed home under the open flap and a Famicom cart on its connector
  use case = assembly("main.asm")
  use carts = part("carts.part")
  joint carts_on = fixed(case.base.origin_frame, carts.origin_frame, same_way: true)
}
