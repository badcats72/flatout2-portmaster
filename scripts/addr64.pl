#!/usr/bin/perl
# addr64.pl <lifted C file>...: rewrites guest memory accesses "register + small constant" for 64-bit addressing
# (in place; run on a copy of the lift, after lw.ps1).
#
# MEM32(esi + 0x14C) is (uint32_t)(esi + 0x14C) + guest base: the 32-bit wrap forces an add, a zero-extension and
# the base for every access (three instructions on AArch64). MEM32K(esi, 0x14C) adds the constant in 64 bits
# (arm64_guest.h ADDRK): base + esi is computed once and every [esi + k] becomes one load with an immediate offset.
# The results differ only when register + constant crosses 0 or 4 GB, i.e. an access within 64 KB of either end of
# the guest space, which no valid access makes (the first 64 KB and the top are never mapped on Windows). Constants
# are limited to |k| <= 0xFFFF for that reason: a large constant is usually an array base with an index register
# that may be negative (eax * 4 + 0x6B21D0), and those keep the 32-bit sum.
use strict; use warnings;
my $reg = qr/(?:eax|ebx|ecx|edx|esi|edi|ebp|esp)/;
my $base = qr/$reg(?:\s*\+\s*$reg(?:\s*\*\s*[248])?)?/;
my $k = qr/0x[0-9A-Fa-f]{1,4}u?|\(-0x[0-9A-Fa-f]{1,4}\)|\d{1,5}/;
my %name = (MEM8 => 'MEM8K', MEM16 => 'MEM16K', MEM32 => 'MEM32K', MEM64 => 'MEM64K', MEMF => 'MEMFK', MEMD => 'MEMDK', ADDR => 'ADDRK');
my $total = 0;
for my $file (@ARGV) {
    local $/; open my $in, '<', $file or die "$file: $!"; my $text = <$in>; close $in;
    my $n = ($text =~ s/\b(MEM8|MEM16|MEM32|MEM64|MEMF|MEMD|ADDR)\(\s*($base)\s*\+\s*($k)\s*\)/$name{$1}($2, $3)/g) || 0;
    $total += $n;
    open my $out, '>', $file or die "$file: $!"; print $out $text; close $out;
}
print "addr64: $total accesses rewritten in ", scalar(@ARGV), " files\n";
