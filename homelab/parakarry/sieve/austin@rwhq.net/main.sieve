# Austin's active script. CI uploads it and turns it on (see ../README.md).
require ["envelope", "envelope-dsn", "fileinto", "include", "mailbox", "special-use"];

# Private rules from the private mailrules repo run first. The deploy adds
# them when it can; :optional skips them when they aren't there.
include :personal :optional "private";

# kc0vfe.net: the catch-all sends every name here, so check the address the
# sender used (orcpt). Names not listed go to Junk.
if allof (envelope :domain :is "orcpt" "kc0vfe.net",
          not envelope :localpart :is "orcpt" ["cq", "austin", "postmaster"]) {
    fileinto :specialuse "\\Junk" "Junk Mail";
    stop;
}
