import asyncio

from armada_touch.client import (
    calibrate_gyro,
    get_state,
    patch_config,
    restart_service,
    test_vibration,
)


class Plugin:
    # Offload blocking socket and systemctl calls so Decky's asyncio loop never stalls.
    async def get_state(self):
        return await asyncio.to_thread(get_state)

    async def patch_config(self, changes):
        return await asyncio.to_thread(patch_config, changes)

    async def test_vibration(self):
        return await asyncio.to_thread(test_vibration)

    async def calibrate_gyro(self):
        return await asyncio.to_thread(calibrate_gyro)

    async def restart_service(self):
        return await asyncio.to_thread(restart_service)
