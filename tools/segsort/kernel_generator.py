# Segmented sort kernels as koi C, from wb_segsort's kernel generator (MIT,
# Hollin Wilkins): bitonic networks in registers (Hou et al., "Fast Segmented
# Sort on GPUs"), extended across subgroups through shared memory, and a
# shared-memory merge for the longest buckets.
#
# The kernels are specialized for koivg: keys are the .xy of the records in
# source (kvg__tile), and a bucket kernel writes the sorted records
# (sorted[i] = source[value index]) instead of keys and value indices. The
# tile sort (the merge spill's first step) writes keys and value indices.
#
#   python3 tools/segsort/kernel_generator.py test-transposer

import sys
from math import log2
from dataclasses import dataclass

INDENT_SPACES = 4
INDENT1 = " " * INDENT_SPACES

# the record type the keys are read from
RECORDS = "kvg__tile"


def u(x) -> str:
    return f"{x}u"


@dataclass(frozen=True)
class KernelArgs:
    N: int          # segment length
    M: int          # number of threads (lanes) cooperating on a segment
    wpt: int        # work items per thread = N // M
    R: int          # number of threads in subgroup (for register shuffling),
                    # must be <= the subgroup size of the device
    mode: str       # "reg" | "wg" | "hybrid" | "hybmerge"
    is_block: bool  # block store if true, otherwise striped store

    def name(self):
        store = "block" if self.is_block else "striped"
        if self.mode == "hybrid":
            return f"segsort_hybrid_sg{self.R}_n{self.N}_m{self.M}_{store}"
        if self.mode == "hybmerge":
            smem_k = 16 if 8 * self.N <= 16384 else 32
            return f"segsort_hybmerge_sg{self.R}_smem{smem_k}k_n{self.N}_m{self.M}_{store}"
        return f"segsort_{self.mode}_n{self.N}_m{self.M}_{store}"


class Transposer:
    def __init__(self, N: int, M: int):
        self.N = N
        self.M = M
        self.WPT = N // M
        self.lane_swaps = (M.bit_length() - 1)
        self.register_swaps = (self.WPT.bit_length() - 1)

        # initial state after sorting is:
        # lane_bits | register_bits (lane bits hi, register bits lo)
        # target bit state after transpose is:
        # register bits (unsorted) : lane_bits (sorted) means (register bits hi, lane bits lo)
        # register bits do not need to be sorted because we will build a remap
        #   array that maps the register index to global index
        self.register_bits = [i for i in range(self.register_swaps)]
        self.lane_bits = [i + self.register_swaps for i in range(self.lane_swaps)]

    def swap(self, lane_bit: int, register_bit: int):
        self.lane_bits[lane_bit], self.register_bits[register_bit] = self.register_bits[register_bit], self.lane_bits[lane_bit]

    def build(self):
        if self.lane_swaps == 0 or self.register_swaps == 0:
            return [], [0]

        # generate swap pairs
        swaps = []
        for lane_bit in range(self.lane_swaps):
            register_bit = lane_bit % self.register_swaps
            self.swap(lane_bit, register_bit)
            swaps.append((lane_bit, register_bit))

        # generate register indices
        bit_map = [bit - self.lane_swaps for bit in self.register_bits]
        register_map = []
        for ri in range(self.WPT):
            r = 0
            for j, bit in enumerate(bit_map):
                if ri & (1 << j):
                    r = r | (1 << bit)
            register_map.append(r)

        return swaps, register_map


class KernelGenerator:
    _tmp_index: int

    def __init__(self, wg: int = 256):
        self._tmp_index = 0
        # the bucket kernels' workgroup size (segments per workgroup: wg / M)
        self.wg = wg

    def tmp(self) -> str:
        tmp_index = self._tmp_index
        self._tmp_index += 1
        return f"tmp_{tmp_index}"

    @staticmethod
    def _indent(text: str, indent: int) -> str:
        prefix = " " * indent * INDENT_SPACES
        return "\n".join(prefix + line if line else line
                         for line in text.split("\n"))

    # swap key/value pairs
    def swap(self, a: int, b: int, indent: int) -> str:
        tk = self.tmp()
        tv = self.tmp()

        body = f"""// swap({a},{b})
{{
    const unsigned {tk} = keys[{a}]; keys[{a}] = keys[{b}]; keys[{b}] = {tk};
    const unsigned {tv} = values[{a}]; values[{a}] = values[{b}]; values[{b}] = {tv};
}}"""
        return self._indent(body, indent)

    # swap key/value pairs if keys[a] > keys[b]
    # tie break with value index
    def cmp_swap(self, a: int, b: int, indent: int) -> str:
        inner = self.swap(a, b, 1)
        body = f"""// cmp_swap({a},{b})
if (keys[{a}] > keys[{b}] || (keys[{a}] == keys[{b}] && values[{a}] > values[{b}])) {{
{inner}
}}"""
        return self._indent(body, indent)

    # exchanges registers within a thread
    def exch_local(self, rmask: int, wpt: int, indent: int) -> str:
        swaps = []
        for i in range(wpt):
            j = i ^ rmask
            if i < j:
                swaps.append(self.cmp_swap(i, j, 1))

        inner = "\n".join(swaps)
        body = f"""// exch_local({rmask},{wpt})
{{
{inner}
}}"""
        return self._indent(body, indent)

    # exchanges registers within a subgroup, different threads
    # Called _exch_primitive in Hou et al
    # This operation swaps registers between cooperating threads in a subgroup
    # r - register index to swap (contains key being compared between the two threads)
    # tmask - bit mask to find cooperating thread
    # swbit - 1/0, determines which threads perform the swap
    def _exch_subgroup(self, pairs, tmask: int, swbit: int, indent: int) -> str:
        reads, stmts = [], []

        for dst, src in pairs:
            pk, pv = self.tmp(), self.tmp()
            stmts.append(f"const unsigned {pk} = koi_subgroup_shuffle_xor(keys[{src}], {tmask}u);")
            stmts.append(f"const unsigned {pv} = koi_subgroup_shuffle_xor(values[{src}], {tmask}u);")
            reads.append((dst, pk, pv))
        bit = self.tmp()
        stmts.append(f"const kvg_bool {bit} = (((local_tid) >> ({swbit}u)) & ((1u << (1u)) - 1u)) != 0u;")
        for dst, pk, pv in reads:
            less = self.tmp()
            stmts.append(f"const kvg_bool {less} = keys[{dst}] < {pk} || (keys[{dst}] == {pk} && values[{dst}] < {pv});")
            stmts.append(f"if ({bit} == {less}) {{ keys[{dst}] = {pk}; values[{dst}] = {pv}; }}")

        inner = "\n".join(INDENT1 + s for s in stmts)
        body = f"""// _exch_subgroup({pairs},{tmask},{swbit})
{{
{inner}
}}"""
        return self._indent(body, indent)

    # exchanges registers within a workgroup using shared memory
    # this works to exchange data within a subgroup, but not as efficient as _exch_subgroup
    # avoid this by tuning N, M, and R properly
    # this could fail on Metal, as a workgroup barrier is not a strong guarantee if workgroup_size <= 32
    def _exch_workgroup(self, pairs, tmask: int, swbit: int, wpt: int, indent: int) -> str:
        srcs = sorted({src for _, src in pairs})
        stmts = []
        for s in srcs:
            stmts.append(f"smem_keys[koi_local_index * {wpt}u + {s}u] = keys[{s}];")
            stmts.append(f"smem_vals[koi_local_index * {wpt}u + {s}u] = values[{s}];")
        stmts.append("koi_workgroup_barrier();")
        bit, partner = self.tmp(), self.tmp()
        stmts.append(f"const kvg_bool {bit} = (((local_tid) >> ({swbit}u)) & ((1u << (1u)) - 1u)) != 0u;")
        stmts.append(f"const unsigned {partner} = seg_base + (local_tid ^ {tmask}u);")
        for dst, src in pairs:
            pk, pv, less = self.tmp(), self.tmp(), self.tmp()
            stmts.append(f"const unsigned {pk} = smem_keys[{partner} * {wpt}u + {src}u];")
            stmts.append(f"const unsigned {pv} = smem_vals[{partner} * {wpt}u + {src}u];")
            stmts.append(f"const kvg_bool {less} = keys[{dst}] < {pk} || (keys[{dst}] == {pk} && values[{dst}] < {pv});")
            stmts.append(f"if ({bit} == {less}) {{ keys[{dst}] = {pk}; values[{dst}] = {pv}; }}")
        stmts.append("koi_workgroup_barrier();")

        inner = "\n".join(INDENT1 + s for s in stmts)
        body = f"""// _exch_workgroup({pairs},{tmask},{swbit})
{{
{inner}
}}"""
        return self._indent(body, indent)

    # dispatches to subgroup or workgroup variant based on R
    # this is the exchange primitive in Hou et al, extended to work across
    #   subgroups as well
    def _exch(self, kernel: KernelArgs, pairs, tmask: int, swbit: int, indent: int) -> str:
        if tmask < kernel.R:
            return self._exch_subgroup(pairs, tmask, swbit, indent)
        return self._exch_workgroup(pairs, tmask, swbit, kernel.wpt, indent)

    # the _exch_intxn primitive from Hou et al, extended to work across subgroups
    def exch_intxn(self, kernel: KernelArgs, tmask: int, swbit: int, indent: int) -> str:
        wpt = kernel.wpt

        inner = self._exch(kernel, [(r, wpt - 1 - r) for r in range(wpt)], tmask, swbit, 1)
        body = f"""// exch_intxn(tmask:{tmask},swbit:{swbit},wpt:{wpt})
{{
{inner}
}}"""
        return self._indent(body, indent)

    # the _exch_paral primitive from Hou et al, extended to work across subgroups
    def exch_paral(self, kernel: KernelArgs, tmask: int, swbit: int, indent: int) -> str:
        wpt = kernel.wpt

        inner = self._exch(kernel, [(r, r) for r in range(wpt)], tmask, swbit, 1)
        body = f"""// exch_paral(tmask:{tmask},swbit:{swbit},wpt:{wpt})
{{
{inner}
}}"""
        return self._indent(body, indent)

    # Algorithm 1 from Hou et al
    def reg_sort(self, kernel: KernelArgs, indent: int) -> str:
        N, M = kernel.N, kernel.M
        p = int(log2(N))
        pt = int(log2(M))
        wpt = kernel.wpt
        stages = []

        def coop_thrd_size(x): return 1 << (pt - min(pt, x - 1))
        def coop_elem_size(x): return 1 << (p - x + 1)
        def swbit_of(cts): return int(log2(cts)) - 1

        for l in range(p, 0, -1):
            cts = coop_thrd_size(l)
            if cts == 1:
                stages.append(self.exch_local(coop_elem_size(l) - 1, wpt, 0))
            else:
                stages.append(self.exch_intxn(kernel, cts - 1, swbit_of(cts), 0))

            for k in range(l + 1, p + 1):
                cts = coop_thrd_size(k)
                if cts == 1:
                    rmask = coop_elem_size(k) - 1
                    stages.append(self.exch_local(rmask ^ (rmask >> 1), wpt, 0))
                else:
                    tmask = cts - 1
                    stages.append(self.exch_paral(kernel, tmask ^ (tmask >> 1), swbit_of(cts), 0))

        return self._indent("\n\n".join(stages), indent)

    # Storing back to global memory, in two modes: block and striped.
    # block stores items back to global memory without any register reordering
    #   Example: Numbers are write indices in global memory after sorting
    #       Thread 1: [10,11,12,13]
    #       Thread 2: [14,15,16,17]
    #
    #       Because data is written by threads in lock step, the index write pairs, in sequence are:
    #           [10,14], [11,15], [12,16], [13,17]
    #       When WPT (items per thread) is greater, the distances between indices is greater, which can cause
    #           additional memory traffic to the GPU, because ranges of memory are written, not just single values
    #
    # striped stores transpose the registers or workgroup memory before writing back to global memory.
    #   Example: Numbers are write indices in global memory after sorting
    #       Thread 1: [10,11,12,13] -> transpose -> [10,12,14,16]
    #       Thread 2: [14,15,16,17] -> transpose -> [11,13,15,17]
    #
    #       So now the data write pairs are coalesced and are written back to global memory in sequence:
    #           [10,11], [12,13], [14,15], [16,17]
    #       The cost of the transpose may outweigh the benefit to memory traffic, so this difference needs to be measured
    #
    # gather: write the sorted records (sorted[i] = source[value index])
    # rather than keys and value indices.
    def store_back(self, kernel: KernelArgs,
                   base: str, length: str,
                   active: str | None, gather: bool, indent: int) -> str:
        if kernel.is_block:
            return self._block_store(base, length, active, kernel.wpt, gather, indent)

        if kernel.mode in ("wg", "hybrid"):
            return self._striped_store_smem(base, length, active, kernel.wpt, kernel.M, gather, indent)
        return self._striped_store_shuffle(base, length, active, kernel.N, kernel.M, gather, indent)

    @staticmethod
    def _write(base: str, index: str, key: str, value: str, gather: bool, indent: str) -> str:
        if gather:
            return f"{indent}sorted[{base} + {index}] = source[{value}];"
        return (f"{indent}global_keys[{base} + {index}] = {key};\n"
                f"{indent}global_value_indices[{base} + {index}] = {value};")

    # writes sorted keys back to global memory without any coalescing
    def _block_store(self, base: str, length: str, active: str | None, wpt: int, gather: bool, indent: int) -> str:
        guard = f"{active} && pos < {length}" if active else f"pos < {length}"
        write = self._write(base, "pos", "keys[r]", "values[r]", gather, "        ")

        body = f"""// block store
for (unsigned r = 0u; r < {wpt}u; r = r + 1u) {{
    const unsigned pos = local_tid * {wpt}u + r;
    if ({guard}) {{
{write}
    }}
}}"""
        return self._indent(body, indent)

    def _striped_store_smem(self, base: str, length: str, active: str | None,
                            wpt: int, M: int, gather: bool, indent: int) -> str:
        guard = f"{active} && j < {length}" if active else f"j < {length}"
        write = self._write(base, "j", f"smem_keys[seg_base * {wpt}u + j]", f"smem_vals[seg_base * {wpt}u + j]",
                            gather, "        ")

        body = f"""// striped (coalesced) store via shared memory
for (unsigned r = 0u; r < {wpt}u; r = r + 1u) {{
    smem_keys[koi_local_index * {wpt}u + r] = keys[r];
    smem_vals[koi_local_index * {wpt}u + r] = values[r];
}}
koi_workgroup_barrier();
for (unsigned c = 0u; c < {wpt}u; c = c + 1u) {{
    const unsigned j = c * {M}u + local_tid;
    if ({guard}) {{
{write}
    }}
}}"""
        return self._indent(body, indent)

    def _striped_store_shuffle(self, base: str, length: str, active: str | None,
                               N: int, M: int, gather: bool, indent: int) -> str:
        wpt = N // M

        if wpt == 1:
            g = f"{active} && local_tid < {length}" if active else f"local_tid < {length}"
            write = self._write(base, "local_tid", "keys[0]", "values[0]", gather, "    ")
            body = f"""// striped (coalesced) store (one key per thread, no transpose)
if ({g}) {{
{write}
}}"""
            return self._indent(body, indent)

        transposer = Transposer(N, M)
        swaps, remap = transposer.build()

        lines = []
        for (lane_bit, register_bit) in swaps:
            mask = 1 << lane_bit
            for hi_register_index in range(wpt):
                if (hi_register_index & (1 << register_bit)) == 0: continue # check if register_bit is 1, this is the right-side of the transpose
                lo_register_index = hi_register_index ^ pow(2, register_bit)

                lines += f"""// swap(lane_bit:{lane_bit},register_bit:{register_bit},hi_register_index:{hi_register_index})
    {{
        const unsigned lo_ex_k = koi_subgroup_shuffle_xor(keys[{lo_register_index}], {mask}u);
        const unsigned lo_ex_v = koi_subgroup_shuffle_xor(values[{lo_register_index}], {mask}u);
        const unsigned hi_ex_k = koi_subgroup_shuffle_xor(keys[{hi_register_index}], {mask}u);
        const unsigned hi_ex_v = koi_subgroup_shuffle_xor(values[{hi_register_index}], {mask}u);
        if ((local_tid & {mask}u) == 0u) {{
            // lo lane: swap self hi register with pair lo register
            keys[{hi_register_index}] = lo_ex_k;
            values[{hi_register_index}] = lo_ex_v;
        }} else {{
            // hi lane: swap self lo register with pair hi register
            keys[{lo_register_index}] = hi_ex_k;
            values[{lo_register_index}] = hi_ex_v;
        }}
    }}""".split("\n")

        if active:
            lines.append(f"    if ({active}) {{")
        else:
            lines.append("    {")
        for i in range(wpt):
            lines.append(f"        {{ const unsigned global_offset = {remap[i]} * {M}u + local_tid;")
            lines.append(f"            if (global_offset < {length}) {{")
            lines.append(self._write(base, "global_offset", f"keys[{i}]", f"values[{i}]", gather, "        ") + " } }")
        lines.append("    }")

        return self._indent("\n".join(lines), indent)

    # a bucket kernel's signature
    def _bucket_signature(self, name: str) -> str:
        return f"""__compute__ koi_workgroup_size({self.wg}u, 1, 1)
void {name}(
    const unsigned * const segments,
    const unsigned * const bin_offsets,
    const unsigned * const bin_indices,
    const {RECORDS} * const source,
    {RECORDS} * const sorted
)
{{"""

    # a bucket kernel's segment (is_active, seg_start, seg_size) and its keys
    # loaded into registers
    def _bucket_load(self, wpt: int) -> str:
        return f"""    const kvg_bool is_active = global_seg < bin_count;
    const unsigned slot = bin_base + ((is_active) ? (global_seg) : (0u));   // clamp so the read is in-range
    const unsigned seg_id = bin_indices[slot];
    const unsigned seg_start = ((seg_id == 0u) ? (0u) : (segments[seg_id - 1u]));
    const unsigned seg_end = segments[seg_id];
    const unsigned seg_size = ((is_active) ? (seg_end - seg_start) : (0u));

    unsigned keys[{wpt}];
    unsigned values[{wpt}];

    for (unsigned r = 0u; r < {wpt}u; r = r + 1u) {{
        const unsigned pos = local_tid * {wpt}u + r;
        if (is_active && pos < seg_size) {{
            keys[r] = source[seg_start + pos].xy;
            values[r] = seg_start + pos;
        }} else {{
            keys[r] = 0xffffffffu;
            values[r] = 0xffffffffu;
        }}
    }}"""

    @staticmethod
    def _bin(N: int) -> str:
        BIN = u(N.bit_length() - 1)
        return f"""    const unsigned bin_base = (({BIN} == 0u) ? (0u) : (bin_offsets[{BIN} - 1u]));
    const unsigned bin_count = bin_offsets[{BIN}] - bin_base;"""

    # create a register-based sorting kernel
    def sort_kernel_reg(self, kernel: KernelArgs, name: str) -> str:
        N, M, wpt = kernel.N, kernel.M, kernel.wpt
        stages = self.reg_sort(kernel, 1)
        store = self.store_back(kernel, "seg_start", "seg_size", "is_active", True, 1)
        return f"""{self._bucket_signature(name)}

{self._bin(N)}

    const unsigned local_tid = koi_subgroup_invocation_id & ({M}u - 1u);
    const unsigned wg_index = koi_workgroup_id.x + koi_workgroup_id.y * koi_num_workgroups.x;
    const unsigned global_seg = (wg_index * {self.wg}u + koi_local_index) / {M}u;

{self._bucket_load(wpt)}

{stages}

{store}
}}
"""

    # create a shared-memory-based sorting kernel (wg), or a register ->
    # shared memory one (hybrid): the same source, R decides each exchange
    def sort_kernel_workgroup(self, kernel: KernelArgs, name: str) -> str:
        N, M, wpt = kernel.N, kernel.M, kernel.wpt
        stages = self.reg_sort(kernel, 1)
        store = self.store_back(kernel, "seg_start", "seg_size", "is_active", True, 1)
        return f"""{self._bucket_signature(name)}
    __workgroup__ unsigned smem_keys[{self.wg}u * {wpt}u];
    __workgroup__ unsigned smem_vals[{self.wg}u * {wpt}u];

{self._bin(N)}

    const unsigned local_tid = koi_local_index % {M}u;
    const unsigned seg_base = koi_local_index - local_tid;
    const unsigned wg_index = koi_workgroup_id.x + koi_workgroup_id.y * koi_num_workgroups.x;
    const unsigned global_seg = (wg_index * {self.wg}u + koi_local_index) / {M}u;

{self._bucket_load(wpt)}

{stages}

{store}
}}
"""

    # register bitonic sorting network -> shared-memory merge kernel
    def sort_kernel_hybrid_merge(self, kernel: KernelArgs, name: str) -> str:
        N, M, sg = kernel.N, kernel.M, kernel.R
        wpt = kernel.wpt
        RUN = sg * wpt
        P = int(log2(M // sg))

        run_kernel = KernelArgs(RUN, sg, wpt, sg, "reg", kernel.is_block)
        reg_sort = self.reg_sort(run_kernel, 1)

        run = RUN
        passes = []
        for p in range(P):
            merged = 2 * run
            passes.append(f"// merge pass {p}\n" + self._merge_pass(run, wpt))
            run = merged
        merge_passes = "\n".join(passes)

        if kernel.is_block:
            store = f"""    for (unsigned r = 0u; r < {wpt}u; r = r + 1u) {{
        const unsigned pos = local_tid * {wpt}u + r;
        if (is_active && pos < seg_size) {{
            sorted[seg_start + pos] = source[smem_vals[pos]];
        }}
    }}"""
        else:
            store = f"""    for (unsigned c = 0u; c < {wpt}u; c = c + 1u) {{
        const unsigned j = c * {M}u + local_tid;
        if (is_active && j < seg_size) {{
            sorted[seg_start + j] = source[smem_vals[j]];
        }}
    }}"""

        return f"""{self._bucket_signature(name)}
    __workgroup__ unsigned smem_keys[{N}u];
    __workgroup__ unsigned smem_vals[{N}u];

{self._bin(N)}

    const unsigned local_tid = koi_local_index % {M}u;
    const unsigned wg_index = koi_workgroup_id.x + koi_workgroup_id.y * koi_num_workgroups.x;
    const unsigned global_seg = (wg_index * {self.wg}u + koi_local_index) / {M}u;

{self._bucket_load(wpt)}

{reg_sort}

    // stage the sorted runs into shared memory (blocked layout)
    for (unsigned r = 0u; r < {wpt}u; r = r + 1u) {{
        smem_keys[local_tid * {wpt}u + r] = keys[r];
        smem_vals[local_tid * {wpt}u + r] = values[r];
    }}
    koi_workgroup_barrier();

    const unsigned base = local_tid * {wpt}u;   // this thread's blocked output range [base, base+{wpt}u)

{merge_passes}
{store}
}}
"""

    def _merge_pass(self, run: int, wpt: int) -> str:
        merged = 2 * run
        return f"""    // merge pass: two sorted runs of {run} -> {merged} (register-staged)
    {{
        const unsigned group_base = (base / {merged}u) * {merged}u;
        const unsigned diag = base - group_base;
        const unsigned a_base = group_base;
        const unsigned b_base = group_base + {run}u;
        // merge-path: binary search the diagonal for this thread's A/B split
        unsigned lo = ((diag > {run}u) ? (diag - {run}u) : (0u));
        unsigned hi = KVG_MIN(diag, {run}u);
        while (lo < hi) {{
            const unsigned mid = (lo + hi) >> 1u;
            const unsigned ak = smem_keys[a_base + mid];
            const unsigned av = smem_vals[a_base + mid];
            const unsigned bpos = b_base + (diag - 1u - mid);
            const unsigned bk = smem_keys[bpos];
            const unsigned bv = smem_vals[bpos];
            if (ak < bk || (ak == bk && av <= bv)) {{ lo = mid + 1u; }} else {{ hi = mid; }}
        }}
        unsigned ai = lo;
        unsigned bi = diag - lo;
        // merge this thread's {wpt}u outputs into registers (the pong)
        unsigned out_keys[{wpt}];
        unsigned out_vals[{wpt}];
        for (unsigned k = 0u; k < {wpt}u; k = k + 1u) {{
            const kvg_bool take_a = bi >= {run}u || (ai < {run}u && (smem_keys[a_base + ai] < smem_keys[b_base + bi] || (smem_keys[a_base + ai] == smem_keys[b_base + bi] && smem_vals[a_base + ai] <= smem_vals[b_base + bi])));
            if (take_a) {{
                out_keys[k] = smem_keys[a_base + ai];
                out_vals[k] = smem_vals[a_base + ai];
                ai = ai + 1u;
            }} else {{
                out_keys[k] = smem_keys[b_base + bi];
                out_vals[k] = smem_vals[b_base + bi];
                bi = bi + 1u;
            }}
        }}
        koi_workgroup_barrier();     // every read is done before any write-back
        koi_storage_barrier();       // this is an apparent bug in Metal, where the workgroup barrier above is apparently not honored
        for (unsigned k = 0u; k < {wpt}u; k = k + 1u) {{
            smem_keys[base + k] = out_keys[k];
            smem_vals[base + k] = out_vals[k];
        }}
    }}
    koi_workgroup_barrier();"""

    def sort_kernel(self, kernel: KernelArgs, name: str) -> str:
        if kernel.mode == "reg":
            return self.sort_kernel_reg(kernel, name)
        if kernel.mode in ("wg", "hybrid"):
            return self.sort_kernel_workgroup(kernel, name)
        if kernel.mode == "hybmerge":
            return self.sort_kernel_hybrid_merge(kernel, name)
        raise ValueError(f"no kernel family {kernel.mode}")

    # segments of one key are already sorted: each record copied
    def sort_kernel_n1(self, name: str) -> str:
        return f"""{self._bucket_signature(name)}
    const unsigned bin_count = bin_offsets[0];

    const unsigned local_tid = koi_local_index;
    const unsigned seg_base = koi_local_index - local_tid;
    const unsigned wg_index = koi_workgroup_id.x + koi_workgroup_id.y * koi_num_workgroups.x;
    const unsigned global_seg = wg_index * {self.wg}u + koi_local_index;

    if (global_seg >= bin_count) {{
        return;
    }}

    const unsigned seg_id = bin_indices[global_seg];
    const unsigned seg_start = ((seg_id == 0u) ? (0u) : (segments[seg_id - 1u]));

    sorted[seg_start] = source[seg_start];
}}
"""

    # the merge spill's tile sort: one workgroup per N-key tile of a long
    # segment, writing keys and value indices for the merge
    def tile_sort_kernel(self, kernel: KernelArgs, name: str) -> str:
        N, M = kernel.N, kernel.M
        wpt = kernel.wpt
        stages = self.reg_sort(kernel, 1)
        store = self.store_back(kernel, "tile_lo", "tile_len", None, False, 1)
        return f"""__compute__ koi_workgroup_size({M}u, 1, 1)
void {name}(
    unsigned * const global_keys,
    unsigned * const global_value_indices,
    const kvg__segsort_tile_info * const tiles,
    const kvg__segsort_tile_meta * const tile_meta,
    const {RECORDS} * const source
)
{{
    __workgroup__ unsigned smem_keys[{M}u * {wpt}u];
    __workgroup__ unsigned smem_vals[{M}u * {wpt}u];
    const unsigned GID = koi_workgroup_id.x + koi_workgroup_id.y * koi_num_workgroups.x;
    if (GID >= tile_meta[0].tile_count) {{ return; }}

    const kvg__segsort_tile_info info = tiles[GID];
    const unsigned tile_lo = info.seg_start + info.offset;
    const unsigned tile_len = KVG_MIN({N}u, info.seg_size - info.offset);

    const unsigned local_tid = koi_local_index;
    const unsigned seg_base = 0u;

    unsigned keys[{wpt}];
    unsigned values[{wpt}];

    for (unsigned r = 0u; r < {wpt}u; r = r + 1u) {{
        const unsigned pos = local_tid * {wpt}u + r;
        if (pos < tile_len) {{
            keys[r] = source[tile_lo + pos].xy;
            values[r] = tile_lo + pos;
        }} else {{
            keys[r] = 0xffffffffu;
            values[r] = 0xffffffffu;
        }}
    }}

{stages}

{store}
}}
"""


def test_transpose(N: int, M: int):
    t = Transposer(N, M)

    # original block matrix: rows are lanes, columns registers
    matrix = [[row * t.WPT + col for col in range(t.WPT)] for row in range(M)]
    # the expected write order
    transpose_matrix = [[col * M + row for col in range(t.WPT)] for row in range(M)]

    swaps, register_map = t.build()

    for lane_bit, register_bit in swaps:
        for lane in range(M):
            # simulate lanes
            lane_pair = lane ^ pow(2, lane_bit)

            for r in range(t.WPT):
                # find the right-side register
                if r & (1 << register_bit) == 0: continue # skip registers without bit set

                register_index = r # right-side for lo lane
                exchange_register_index = r ^ pow(2, register_bit) # left-side for hi lane

                if lane & pow(2, lane_bit) == 0: # check this is the low lane
                    matrix[lane][register_index], matrix[lane_pair][exchange_register_index] = matrix[lane_pair][exchange_register_index], matrix[lane][register_index]

    for row in matrix:
        row_copy = row.copy()
        for i in range(t.WPT):
            row[register_map[i]] = row_copy[i]

    return matrix == transpose_matrix


TRANSPOSER_TESTS = [
    (4, 2), (8, 2), (16, 2), (4, 4), (8, 4), (16, 4), (16, 8),
    (32, 8), (64, 32), (128, 16), (128, 32), (128, 64),
]


def test_transposer():
    failed = 0
    for N, M in TRANSPOSER_TESTS:
        if not test_transpose(N, M):
            failed += 1
            print(f"N({N}), M({M}) FAILED!!!")
    if failed > 0:
        print(f"failed: {failed}/{len(TRANSPOSER_TESTS)}")
    print(f"passed: {len(TRANSPOSER_TESTS) - failed}/{len(TRANSPOSER_TESTS)}")
    return failed == 0


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "test-transposer":
        sys.exit(0 if test_transposer() else 1)
    print(__doc__ if __doc__ else "usage: kernel_generator.py test-transposer")
