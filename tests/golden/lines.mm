\ module lines 0.1 words written over several lines
\ the body of a word may go on in indented lines
hyp   dup *        \ a squared
      swap dup *   \ b squared
      + sqrt
: cube   dup dup
         * * ;
: avg3   + +       \ the sum
         3 /
;
last  [1 2;
       3 4] det
