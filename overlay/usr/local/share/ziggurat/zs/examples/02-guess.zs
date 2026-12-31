// Guess the number. Runs in the Shell:  zs 02-guess.zs
INT secret = RAND(1, 100);
INT tries = 0;
PRINT "I'm thinking of a number from 1 to 100.";

WHILE TRUE {
    STR said = INPUT("Your guess: ");
    INT guess = 0;
    TRY { guess = INT(said); } CATCH { PRINT "That is not a number."; CONTINUE; }
    tries++;
    IF guess < secret { PRINT "Higher!"; }
    ELSE IF guess > secret { PRINT "Lower!"; }
    ELSE BREAK;
}
PRINT "Yes! You needed", tries, "tries.";
