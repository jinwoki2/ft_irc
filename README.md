# ft_irc

## Design Notes

### Why Custom 7-bit ASCII Helpers Instead of `<cctype>`
- **Undefined Behavior prevention**: Passing a negative `char` value (such as non-ASCII octets `>= 0x80` on platforms with signed `char`) directly to `<cctype>` functions (`std::isalpha`, `std::isdigit`, `std::toupper`, `std::tolower`) causes Undefined Behavior.
- **Locale independence & RFC 2812 compliance**: `<cctype>` depends on the active C locale, whereas RFC 2812 IRC grammar strictly defines `letter` (`%x41-5A / %x61-7A`) and `digit` (`%x30-39`) in 7-bit ASCII.
