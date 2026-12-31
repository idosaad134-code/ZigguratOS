// Reads a text file and counts its words.  zs 07-words.zs Notes.txt
STR file = LEN(ARGS) > 0 ? ARGS[0] : "~/Notes.txt";
IF NOT EXISTS(file) { PRINT "There is no file", file; EXIT(1); }

MAP count = {};
FOR word IN SPLIT(LOWER(READ(file))) {
    word = REPLACE(REPLACE(word, ".", ""), ",", "");
    IF word == "" CONTINUE;
    IF HAS(count, word) { count[word] += 1; } ELSE { count[word] = 1; }
}
FUNC more(a, b) { RETURN count[b] - count[a]; }
LIST words = SORT(KEYS(count), more);
PRINT LEN(words), "different words. The most used ones:";
FOR w IN SLICE(words, 0, 10) {
    PRINT PAD(w, 14), "#" * count[w], count[w];
}
