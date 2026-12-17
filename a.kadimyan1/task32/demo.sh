#!/bin/bash
M=${M:-100}
N=$((2 * M + 1))
i=1
rm -f x.txt y.txt out.txt
while [ $i -le $M ]; do
  echo "xxxx message $i" >> x.txt
  echo "yyyy message $i" >> y.txt
  i=$((i + 1))
done
./server > out.txt &
SP=$!
sleep 1
time {
  ./client < x.txt &
  ./client < y.txt &
  while [ $(( $(wc -l < out.txt) )) -lt $N ]; do :; done
}
kill $SP
wait $SP 2>/dev/null
echo "lines in out.txt: $(wc -l < out.txt)"