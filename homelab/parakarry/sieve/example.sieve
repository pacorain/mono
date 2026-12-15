# Example only: not deployed, since it isn't in a mailbox folder (see README.md).
# Files mail from GitHub into a "GitHub" folder.
require ["fileinto", "mailbox"];

if address :domain :is "from" "github.com" {
    fileinto :create "GitHub";
}
