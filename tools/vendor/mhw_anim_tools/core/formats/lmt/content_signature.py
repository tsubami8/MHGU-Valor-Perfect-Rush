from dataclasses import fields
from operator import attrgetter
from .model import LmtTrackHeader

_track_header = attrgetter(*(field.name for field in fields(LmtTrackHeader)
                             if field.name not in {"buffer_offset", "lerp_offset"}))
def track_content_signature(track):
    return _track_header(track.header), track.raw_buffer, track.lerp_basis
