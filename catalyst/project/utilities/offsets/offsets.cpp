#include <stdafx.hpp>

bool offsets::initialize( )
{
	// csgo_input
	{
		const auto initial = g::memory.find_pattern( g::modules.client, od::pattern::csgo_input );
		if ( !initial )
		{
			return false;
		}

		csgo_input = g::memory.resolve_rip( initial );
		if ( !csgo_input )
		{
			return false;
		}
	}

	// entity_list
	{
		const auto initial = g::memory.find_pattern( g::modules.client, od::pattern::entity_list );
		if ( !initial )
		{
			return false;
		}

		entity_list = g::memory.resolve_rip( initial );
		if ( !entity_list )
		{
			return false;
		}
	}

	// local_player_controller
	{
		const auto initial = g::memory.find_pattern( g::modules.client, od::pattern::local_player_controller );
		if ( !initial )
		{
			return false;
		}

		local_player_controller = g::memory.resolve_rip( initial );
		if ( !local_player_controller )
		{
			return false;
		}
	}

	// global_vars
	{
		const auto initial = g::memory.find_pattern( g::modules.client, od::pattern::global_vars );
		if ( !initial )
		{
			return false;
		}

		global_vars = g::memory.resolve_rip( initial );
		if ( !global_vars )
		{
			return false;
		}
	}

	// view_matrix
	{
		const auto initial = g::memory.find_pattern( g::modules.client, od::pattern::view_matrix );
		if ( initial )
		{
			view_matrix = g::memory.resolve_rip( initial + od::pattern::view_matrix_lea );
		}

		if ( !view_matrix )
		{
			// the lea pattern drifted in the 12-nov build; static rva is build-pinned
			const auto build = g::memory.read< int >( g::modules.engine2 + od::build_number );

			if ( build == od::build )
			{
				view_matrix = g::modules.client + od::view_matrix;
				g::console.warn( "view matrix pattern miss, using build {} rva.", build );
			}
		}

		if ( !view_matrix )
		{
			return false;
		}
	}

	// view_angles (writable camera angles used to build usercmds)
	{
		const auto build = g::memory.read< int >( g::modules.engine2 + od::build_number );
		if ( build == od::build )
		{
			view_angles = g::modules.client + od::view_angles;
		}

		float angles[ 3 ]{};
		const auto sane = view_angles
			&& g::memory.read( view_angles, angles, sizeof( angles ) )
			&& std::isfinite( angles[ 0 ] ) && std::isfinite( angles[ 1 ] )
			&& std::abs( angles[ 0 ] ) <= 89.5f
			&& std::abs( angles[ 1 ] ) <= 180.001f;

		if ( !sane )
		{
			view_angles = 0;
		}
	}

	return true;
}
