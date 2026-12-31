// The desktop on autopilot: opens Nisaba and writes something in it.
IF NOT ASK("Shall I open the text editor and write a poem?", "Go ahead", "No") { EXIT(); }

OPEN("nisaba");
SLEEP(1500);
TYPE("The temple has seven steps,\nand each step has a colour.\n");
TYPE("Today is " + DATE("%A") + ".\n");
NOTIFY("Ziggurat Script", "The poem is finished.");
