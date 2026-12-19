"""Kiểm tra trực tiếp vector, liên kết kernel và bộ nhớ của hai bản đã build."""
from pathlib import Path
import re
import struct

root = Path(__file__).resolve().parents[1] / "build"
for variant in ("baremetal", "rtos"):
    folder = root / variant
    data = (folder / "firmware.bin").read_bytes()
    link = (folder / "firmware.map").read_text(encoding="utf-8", errors="replace")
    symbols = dict((name, int(addr, 16)) for addr, name in re.findall(
        r"^\s+(0x[0-9a-fA-F]+)\s+(\w+)\s*$", link, re.MULTILINE))
    vectors = struct.unpack_from("<59I", data)
    assert vectors[0] == 0x20005000 and len(data) <= 65536
    for index, name in [(1, "Reset_Handler"), (11, "SVC_Handler"),
                        (14, "PendSV_Handler"), (15, "SysTick_Handler"),
                        (44, "TIM2_IRQHandler"), (45, "TIM3_IRQHandler"),
                        (53, "USART1_IRQHandler")]:
        assert vectors[index] == (symbols[name] | 1), (variant, index, name)
        weak = variant == "baremetal" and index in (11, 14)
        assert (symbols[name] == symbols["Default_Handler"]) == weak
    for sym in ("vTaskStartScheduler", "xTaskCreateStatic", "xQueueGenericCreateStatic"):
        assert (sym in symbols) == (variant == "rtos"), sym
    for sym in ("malloc", "pvPortMalloc", "vPortFree"):
        assert sym not in symbols, sym
    sections = {name: int(size, 16) for name, size in re.findall(
        r"^\.(data|bss|stack)\s+0x\w+\s+(0x\w+)", link, re.MULTILINE)}
    assert len(sections) == 3 and sum(sections.values()) <= 20480
    print(variant, "PASS vectors + kernel, Flash", len(data), "RAM", sections,
          "reserved total", sum(sections.values()))
