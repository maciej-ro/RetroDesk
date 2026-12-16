# Hello from VScript – click the window or the button
window "Hello", 260, 160
clicks = 0

func draw()
  cls black
  text 20, 20, "Hello, RetroDesk!", yellow
  text 20, 50, "Clicks: " + str(clicks), white
end

func onClick(x, y)
  clicks = clicks + 1
  beep 500 + clicks * 40, 60
  disc x, y, 4, cyan
  fill 20, 46, 200, 26, black
  text 20, 50, "Clicks: " + str(clicks), white
end

func reset()
  sound "win"
  clicks = 0
  draw()
end

draw()
button "Reset", 20, 100, 90, 32, reset
