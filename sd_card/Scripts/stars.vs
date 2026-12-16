# Falling stars – a timer moves 20 stars down the window
window "Stars", 300, 220
n = 20
func tick()
  cls black
  for i = 1 to n
    x = (i * 37 + int(time() / 7) * i) % 300
    y = (i * 53 + int(time() / 3)) % 220
    disc x, y, 2, white
  end
  text 10, 196, "VScript timer demo", grey
end
timer 60, tick
