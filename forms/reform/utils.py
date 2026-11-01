def map_keys(map, data):
    get = map.get
    return {get(k, k): v for k, v in data.items()}


def skip_keys(keys, data):
    return {k: v for k, v in data.items() if k not in keys}